#include "native_player.h"
#include "avplayer_abi.h"
#include "software_decode.h"

#include <orbis/AudioOut.h>
#include <orbis/Pad.h>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdatomic.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

enum { PATH_SIZE = 2048, GRAIN = 1024, OUTPUT_RATE = 48000, DIRECT_PAGE = 0x4000 };

typedef struct {
    void *base;
    off_t offset;
    size_t size;
} DecoderMemory;

static void *allocate_decoder_memory(uint32_t alignment, uint32_t size, int type) {
    const size_t align = alignment > DIRECT_PAGE ? alignment : DIRECT_PAGE;
    if (!size || (align & (align - 1))) return NULL;
    const size_t length = (align + size + DIRECT_PAGE - 1) & ~(size_t)(DIRECT_PAGE - 1);
    off_t offset;
    void *base = NULL;
    int rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(),
                                           length, align, type, &offset);
    if (rc >= 0) {
        rc = sceKernelMapDirectMemory(&base, length,
             ORBIS_KERNEL_PROT_CPU_RW | ORBIS_KERNEL_PROT_GPU_RW, 0, offset, align);
        if (rc >= 0 && base) {
            DecoderMemory *header = (DecoderMemory *)((uint8_t *)base + align) - 1;
            *header = (DecoderMemory){base, offset, length};
            return header + 1;
        }
        sceKernelReleaseDirectMemory(offset, length);
    }
    sceKernelDebugOutText(0, "[Orbis Cinema] decoder memory type %d: %#x\n", type, (unsigned)rc);
    return NULL;
}

static void *allocate(void *context, uint32_t alignment, uint32_t size) {
    (void)context;
    return allocate_decoder_memory(alignment, size, ORBIS_KERNEL_WB_ONION);
}

static void *allocate_texture(void *context, uint32_t alignment, uint32_t size) {
    (void)context;
    return allocate_decoder_memory(alignment, size, ORBIS_KERNEL_WC_GARLIC);
}

static void deallocate(void *context, void *memory) {
    (void)context;
    if (!memory) return;
    DecoderMemory header = *((DecoderMemory *)memory - 1);
    sceKernelMunmap(header.base, header.size);
    sceKernelReleaseDirectMemory(header.offset, header.size);
}

static bool readable_movie(const char *path) {
    struct stat info;
    if (stat(path, &info) < 0 || !S_ISREG(info.st_mode)) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool readable = fgetc(file) != EOF;
    fclose(file);
    return readable;
}

static enum PlaybackResult find_usb_movie(char path[PATH_SIZE]) {
    bool mount_visible = false;
    path[0] = 0;
    for (int usb = 0; usb < 8; ++usb) {
        char root[32];
        char candidate[PATH_SIZE];
        snprintf(root, sizeof(root), "/mnt/usb%d", usb);
        snprintf(candidate, sizeof(candidate), "%s/movie.mp4", root);
        if (readable_movie(candidate)) {
            strcpy(path, candidate);
            return PLAYBACK_DONE;
        }

        DIR *directory = opendir(root);
        if (!directory) continue;
        mount_visible = true;
        const struct dirent *entry;
        while ((entry = readdir(directory))) {
            const char *name = entry->d_name;
            size_t length = strlen(name);
            if (name[0] == '.' || length <= 4 || strcasecmp(name + length - 4, ".mp4") != 0)
                continue;
            int written = snprintf(candidate, sizeof(candidate), "%s/%s", root, name);
            if (written < 0 || (size_t)written >= sizeof(candidate)) continue;
            if ((!path[0] || strcmp(candidate, path) < 0) && readable_movie(candidate))
                strcpy(path, candidate);
        }
        closedir(directory);
    }
    if (path[0]) return PLAYBACK_DONE;
    return mount_visible ? PLAYBACK_MISSING : PLAYBACK_NO_USB;
}

static bool find_network_source(char path[PATH_SIZE]) {
    for (int usb = 0; usb < 8; ++usb) {
        snprintf(path, PATH_SIZE, "/mnt/usb%d/orbis-url.txt", usb);
        FILE *file = fopen(path, "rb");
        if (!file) continue;
        char *line = fgets(path, PATH_SIZE, file);
        fclose(file);
        if (!line) continue;
        size_t size = strlen(path);
        if (size == PATH_SIZE - 1) continue;
        path[strcspn(path, "\r\n")] = 0;
        const char *host = strncmp(path, "https://", 8) == 0 ? path + 8 :
                           strncmp(path, "http://", 7) == 0 ? path + 7 : NULL;
        if (host && *host && !strpbrk(host, " \t")) return true;
    }
    return false;
}

static int show(const PlaybackOutput *output, int buffer) {
    return sceVideoOutSubmitFlip(output->video, buffer, ORBIS_VIDEO_OUT_FLIP_VSYNC, (*output->flip)++);
}

static uint32_t clamp8(int value) {
    return value < 0 ? 0 : value > 255 ? 255 : (uint32_t)value;
}

static bool draw_video(uint32_t *pixels, const AvVideoFrame *frame) {
    const typeof(frame->detail.video) *video = &frame->detail.video;
    const unsigned pitch = video->pitch ? video->pitch : video->width;
    const unsigned rows = video->height;
    if (!frame->data || pitch < 2 || pitch > 4096 || rows < 2 || rows > 2160 ||
        (pitch & 1) || (rows & 1) || video->width < 2 || video->width > 4096 ||
        video->left >= video->width || video->left >= pitch ||
        video->right >= pitch - video->left || video->top >= rows ||
        video->bottom >= rows - video->top || video->luma_bits > 8 || video->chroma_bits > 8)
        return false;
    unsigned right = video->right ? pitch - video->right : video->width;
    if (right > pitch || right <= video->left) return false;
    unsigned width = right - video->left;
    unsigned height = rows - video->top - video->bottom;
    unsigned out_width = VIDEO_WIDTH;
    unsigned out_height = height * out_width / width;
    if (out_height > VIDEO_HEIGHT) {
        out_height = VIDEO_HEIGHT;
        out_width = width * out_height / height;
    }
    if (!out_width || !out_height) return false;
    unsigned x0 = (VIDEO_WIDTH - out_width) / 2;
    unsigned y0 = (VIDEO_HEIGHT - out_height) / 2;
    unsigned x_map[VIDEO_WIDTH];
    for (unsigned x = 0; x < out_width; ++x)
        x_map[x] = video->left + x * width / out_width;
    if (out_width != VIDEO_WIDTH || out_height != VIDEO_HEIGHT)
        memset(pixels, 0, VIDEO_WIDTH * VIDEO_HEIGHT * sizeof(*pixels));

    const uint8_t *chroma = frame->data + (size_t)pitch * rows;
    for (unsigned y = 0; y < out_height; ++y) {
        unsigned row = video->top + y * height / out_height;
        const uint8_t *luma_row = frame->data + (size_t)pitch * row;
        const uint8_t *uv_row = chroma + (size_t)pitch * (row / 2);
        uint32_t *dest = pixels + (y0 + y) * VIDEO_WIDTH + x0;
        for (unsigned x = 0; x < out_width; ++x) {
            unsigned sx = x_map[x];
            int luma = luma_row[sx];
            int u = uv_row[sx & ~1u] - 128;
            int v = uv_row[(sx & ~1u) + 1] - 128;
            int l = video->full_range ? 256 * luma : 298 * (luma - 16);
            uint32_t r = clamp8((l + (video->full_range ? 403 : 459) * v + 128) >> 8);
            uint32_t g = clamp8((l - (video->full_range ? 48 : 55) * u -
                                (video->full_range ? 120 : 136) * v + 128) >> 8);
            uint32_t b = clamp8((l + (video->full_range ? 475 : 541) * u + 128) >> 8);
            dest[x] = 0xff000000u | (b << 16) | (g << 8) | r;
        }
    }
    return true;
}

typedef struct {
    int16_t stereo[GRAIN * 2];
    unsigned used;
    unsigned phase;
    unsigned rate;
} AudioGrain;

static void output_audio(int port, AudioGrain *grain, const AvAudioFrame *frame) {
    const unsigned channels = frame->detail.audio.channels;
    const unsigned rate = frame->detail.audio.rate;
    const unsigned bytes = frame->detail.audio.size;
    if (!frame->data || !channels || channels > 8 || rate < 8000 || rate > 192000 ||
        bytes > 65536) return;
    if (grain->rate != rate) {
        grain->rate = rate;
        grain->phase = 0;
    }
    const int16_t *samples = (const int16_t *)frame->data;
    for (unsigned i = 0; i < bytes / (sizeof(*samples) * channels); ++i) {
        grain->phase += OUTPUT_RATE;
        while (grain->phase >= rate) {
            grain->phase -= rate;
            grain->stereo[grain->used * 2] = samples[i * channels];
            grain->stereo[grain->used * 2 + 1] = samples[i * channels + (channels > 1)];
            if (++grain->used == GRAIN) {
                sceAudioOutOutput(port, grain->stereo);
                grain->used = 0;
            }
        }
    }
}

typedef struct {
    const char *path;
    int fd;
    uint64_t length;
} LocalMedia;

static int32_t media_close(void *context) {
    LocalMedia *file = context;
    if (file->fd < 0) return 0;
    int rc = close(file->fd);
    file->fd = -1;
    return rc;
}

static int32_t media_open(void *context, const char *name) {
    (void)name;
    LocalMedia *file = context;
    media_close(file);
    file->fd = open(file->path, O_RDONLY);
    struct stat info;
    if (file->fd < 0 || fstat(file->fd, &info) < 0 || !S_ISREG(info.st_mode) || info.st_size <= 0) {
        media_close(file);
        return -1;
    }
    file->length = (uint64_t)info.st_size;
    return 0;
}

static int32_t media_read(void *context, uint8_t *data, uint64_t position, uint32_t size) {
    const LocalMedia *file = context;
    if (position >= file->length) return 0;
    if (size > file->length - position) size = (uint32_t)(file->length - position);
    if (size > INT32_MAX) size = INT32_MAX;
    return (int32_t)pread(file->fd, data, size, (off_t)position);
}

static uint64_t media_size(void *context) {
    const LocalMedia *file = context;
    return file->length;
}

static void playback_event(void *context, int32_t event, int32_t source, void *detail) {
    (void)source;
    (void)detail;
    if (event == AV_EVENT_READY)
        atomic_store_explicit((atomic_bool *)context, true, memory_order_release);
}

static bool start_local_streams(AvHandle player) {
    int count = sceAvPlayerStreamCount(player);
    if (count <= 0 || count > 128) return false;

    int video = -1;
    int audio = -1;
    for (int i = 0; i < count; ++i) {
        AvStream info = {0};
        if (sceAvPlayerGetStreamInfo(player, (uint32_t)i, &info) < 0) continue;
        if (info.type == AV_STREAM_VIDEO && video < 0) video = i;
        if (info.type == AV_STREAM_AUDIO && audio < 0) audio = i;
    }
    if (video < 0 || sceAvPlayerEnableStream(player, (uint32_t)video) < 0) return false;
    if (audio >= 0) sceAvPlayerEnableStream(player, (uint32_t)audio);
    return sceAvPlayerStart(player) >= 0;
}

static bool get_video_frame(AvHandle player, AvVideoFrame *frame, bool test_fallback) {
    if (sceAvPlayerGetVideoDataEx(player, frame) && frame->data) return true;
    if (!test_fallback) return false;

    // The bundled clip uses dimensions aligned to the decoder's pitch and
    // height requirements. The basic API cannot describe padding for other media.
    AvBasicVideoFrame basic = {0};
    if (!sceAvPlayerGetVideoData(player, &basic) || !basic.data ||
        basic.width != 640 || basic.height != 352) return false;
    *frame = (AvVideoFrame){0};
    frame->data = basic.data;
    frame->timestamp = basic.timestamp;
    frame->detail.video.width = basic.width;
    frame->detail.video.height = basic.height;
    frame->detail.video.pitch = basic.width;
    frame->detail.video.luma_bits = frame->detail.video.chroma_bits = 8;
    return true;
}

static enum PlaybackResult play_avplayer(const PlaybackOutput *output, const char *path,
                                         enum PlaybackSource source) {
    show(output, output->first_screen + PLAYBACK_LOADING);

    static bool av_loaded;
    if (!av_loaded) {
        const int rc = sceSysmoduleLoadModule(ORBIS_SYSMODULE_AV_PLAYER);
        if (rc < 0 && sceSysmoduleIsLoaded(ORBIS_SYSMODULE_AV_PLAYER) != 0) {
            sceKernelDebugOutText(0, "[Orbis Cinema] AvPlayer module: %#x\n", (unsigned)rc);
            return PLAYBACK_INIT_ERROR;
        }
        av_loaded = true;
    }
    LocalMedia file = { .path = path, .fd = -1 };
    atomic_bool source_ready = ATOMIC_VAR_INIT(false);
    const bool manual = source != PLAY_FROM_NETWORK;
    AvInit init = {
        .memory = {NULL, allocate, deallocate, allocate_texture, deallocate},
        .priority = 0x2bc,
        .buffers = 4,
        .autostart = !manual,
        .language = "eng",
    };
    if (manual) {
        init.events.context = &source_ready;
        init.events.notify = playback_event;
        if (media_open(&file, path) < 0) return PLAYBACK_SOURCE_ERROR;
        init.files.context = &file;
        init.files.open = media_open;
        init.files.close = media_close;
        init.files.read_at = media_read;
        init.files.size = media_size;
    }
    AvHandle player = sceAvPlayerInit(&init);
    if (!player) {
        media_close(&file);
        return PLAYBACK_INIT_ERROR;
    }
    int add_result = sceAvPlayerAddSource(player, path);
    if (add_result < 0) {
        sceKernelDebugOutText(0, "[Orbis Cinema] AvPlayer source: %#x\n", (unsigned)add_result);
        sceAvPlayerClose(player);
        media_close(&file);
        return PLAYBACK_SOURCE_ERROR;
    }

    sceAudioOutInit();
    const int audio = sceAudioOutOpen(output->user, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0,
                                     GRAIN, OUTPUT_RATE, ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
    AudioGrain grain = {0};
    enum PlaybackResult result = PLAYBACK_DONE;
    int video_frame = output->first_screen + PLAYBACK_SCREEN_COUNT;
    const int first_video = video_frame;
    int showing = output->first_screen + PLAYBACK_LOADING;
    uint32_t buttons = UINT32_MAX;
    bool paused = false, started = false;
    uint64_t last_picture = sceKernelGetProcessTime();
    uint64_t last_tick = last_picture;
    enum PlaybackResult frame_failure = manual ? PLAYBACK_READY_ERROR : PLAYBACK_FRAME_ERROR;
    bool waiting_for_source = manual;
    const uint64_t source_started = last_picture;

    for (;;) {
        OrbisPadData pad = {0};
        if (scePadReadState(output->pad, &pad) >= 0 && pad.connected) {
            uint32_t pressed = pad.buttons & ~buttons;
            buttons = pad.buttons;
            if (pressed & ORBIS_PAD_BUTTON_CIRCLE) break;
            if (started && (pressed & ORBIS_PAD_BUTTON_CROSS)) {
                int rc = paused ? sceAvPlayerResume(player) : sceAvPlayerPause(player);
                if (rc >= 0) {
                    paused = !paused;
                    grain.used = 0;
                    last_picture = sceKernelGetProcessTime();
                    frame_failure = PLAYBACK_FRAME_ERROR;
                    int buffer = paused ? output->first_screen + PLAYBACK_PAUSED : video_frame;
                    show(output, buffer);
                    showing = buffer;
                }
            }
            if (started && !paused && (pressed & (ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT))) {
                uint64_t now = sceAvPlayerCurrentTime(player);
                if (now < UINT64_C(864000000)) {
                    uint64_t target = pressed & ORBIS_PAD_BUTTON_RIGHT ? now + 10000 :
                                      now > 10000 ? now - 10000 : 0;
                    if (sceAvPlayerJumpToTime(player, target) >= 0) {
                        grain.used = 0;
                        last_picture = sceKernelGetProcessTime();
                        frame_failure = PLAYBACK_FRAME_ERROR;
                    }
                }
            }
        } else {
            buttons = UINT32_MAX;
        }

        const uint64_t now = sceKernelGetProcessTime();
        if (now - last_tick >= 1000000) {
            sceSystemServicePowerTick();
            sceSystemServiceTickVideoPlayback();
            last_tick = now;
        }
        if (waiting_for_source &&
            atomic_load_explicit(&source_ready, memory_order_acquire)) {
            if (!start_local_streams(player)) {
                result = PLAYBACK_START_ERROR;
                break;
            }
            waiting_for_source = false;
            last_picture = now;
            frame_failure = PLAYBACK_FRAME_ERROR;
        }
        if (waiting_for_source && now - source_started > 10000000) {
            result = PLAYBACK_READY_ERROR;
            break;
        }
        if (!paused && !waiting_for_source) {
            AvVideoFrame frame = {0};
            if (get_video_frame(player, &frame, source == PLAY_TEST_AVPLAYER &&
                                now - source_started > 750000)) {
                frame_failure = PLAYBACK_OUTPUT_ERROR;
                if (sceVideoOutIsFlipPending(output->video) <= 0) {
                    int candidate = video_frame == first_video ? first_video + 1 : first_video;
                    if (!draw_video(output->frames[candidate], &frame)) {
                        sceKernelDebugOutText(0, "[Orbis Cinema] frame: %ux%u pitch %u depth %u/%u\n",
                                              frame.detail.video.width, frame.detail.video.height,
                                              frame.detail.video.pitch, frame.detail.video.luma_bits,
                                              frame.detail.video.chroma_bits);
                        result = PLAYBACK_LAYOUT_ERROR;
                        break;
                    }
                    if (show(output, candidate) >= 0) {
                        showing = video_frame = candidate;
                        started = true;
                        last_picture = now;
                        frame_failure = PLAYBACK_FRAME_ERROR;
                    }
                }
            }
            AvAudioFrame pcm = {0};
            if (sceAvPlayerGetAudioData(player, &pcm) && audio >= 0)
                output_audio(audio, &grain, &pcm);

            if (started && !sceAvPlayerIsActive(player)) break;
            if (now - last_picture > 20000000) {
                result = frame_failure;
                break;
            }
            const int buffering = output->first_screen + PLAYBACK_LOADING;
            if (now - last_picture > 2500000 && showing != buffering) {
                show(output, buffering);
                showing = buffering;
            }
        }
        sceKernelUsleep(2000);
    }
    if (audio >= 0) sceAudioOutClose(audio);
    sceAvPlayerClose(player);
    media_close(&file);
    return result;
}

typedef struct {
    const PlaybackOutput *output;
    uint32_t buttons;
    bool cancelled, paused, seek_pending;
    int64_t position, seek_to, clock_pts;
    uint64_t clock_wall, power_tick;
    int first_buffer, last_buffer, audio_port;
    AudioGrain grain;
} SoftwareSession;

static void software_input(SoftwareSession *session) {
    const PlaybackOutput *output = session->output;
    uint64_t now = sceKernelGetProcessTime();
    if (now - session->power_tick >= 1000000) {
        sceSystemServicePowerTick();
        sceSystemServiceTickVideoPlayback();
        session->power_tick = now;
    }
    OrbisPadData pad = {0};
    if (scePadReadState(output->pad, &pad) < 0 || !pad.connected) {
        session->buttons = UINT32_MAX;
        return;
    }
    uint32_t pressed = pad.buttons & ~session->buttons;
    session->buttons = pad.buttons;
    if (pressed & ORBIS_PAD_BUTTON_CIRCLE) session->cancelled = true;
    if (session->last_buffer < 0) return;
    if (pressed & ORBIS_PAD_BUTTON_CROSS) {
        session->paused = !session->paused;
        session->clock_wall = 0;
        session->grain.used = 0;
        show(output, session->paused ? output->first_screen + PLAYBACK_PAUSED : session->last_buffer);
    }
    if (!session->paused && (pressed & (ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT))) {
        int64_t target = session->position + (pressed & ORBIS_PAD_BUTTON_RIGHT ? 10000000 : -10000000);
        session->seek_to = target > 0 ? target : 0;
        session->seek_pending = true;
    }
}

static int software_control(void *context, int64_t *seek_us) {
    SoftwareSession *session = context;
    do {
        software_input(session);
        if (session->cancelled) return -1;
        if (session->seek_pending) {
            *seek_us = session->seek_to;
            session->seek_pending = false;
            session->clock_wall = 0;
            session->grain.used = 0;
            return 1;
        }
        if (session->paused) sceKernelUsleep(5000);
    } while (session->paused);
    return 0;
}

static int software_pace(SoftwareSession *session, int64_t pts) {
    for (;;) {
        software_input(session);
        if (session->cancelled || session->seek_pending) return 1;
        if (!session->paused) {
            uint64_t now = sceKernelGetProcessTime();
            if (pts == INT64_MIN) return 0;
            if (!session->clock_wall) {
                session->clock_wall = now;
                session->clock_pts = pts;
            }
            int64_t wait = pts - session->clock_pts - (int64_t)(now - session->clock_wall);
            // Recover from large timestamp discontinuities.
            if (wait > 5000000) {
                session->clock_wall = now;
                session->clock_pts = pts;
                wait = 0;
            }
            if (wait <= 0) return 0;
        }
        sceKernelUsleep(2000);
    }
}

static int software_video(void *context, const SoftwarePicture *picture, int64_t pts) {
    SoftwareSession *session = context;
    if (software_pace(session, pts)) return 1;
    const int width = picture->width, height = picture->height;
    if (width <= 0 || width > 4096 || height <= 0 || height > 2160) return -1;
    const PlaybackOutput *output = session->output;
    uint64_t deadline = sceKernelGetProcessTime() + 250000;
    while (sceVideoOutIsFlipPending(output->video) > 0) {
        software_input(session);
        if (session->cancelled || session->seek_pending || session->paused) return 1;
        if (sceKernelGetProcessTime() >= deadline) return -1;
        sceKernelUsleep(1000);
    }

    int candidate = session->last_buffer == session->first_buffer ? session->first_buffer + 1 : session->first_buffer;
    uint32_t *pixels = output->frames[candidate];
    int out_w = VIDEO_WIDTH, out_h = height * out_w / width;
    if (out_h > VIDEO_HEIGHT) {
        out_h = VIDEO_HEIGHT;
        out_w = width * out_h / height;
    }
    if (out_w <= 0 || out_h <= 0) return -1;
    int x0 = (VIDEO_WIDTH - out_w) / 2, y0 = (VIDEO_HEIGHT - out_h) / 2;
    if (out_w != VIDEO_WIDTH || out_h != VIDEO_HEIGHT)
        memset(pixels, 0, VIDEO_WIDTH * VIDEO_HEIGHT * sizeof(*pixels));
    int column[VIDEO_WIDTH];
    for (int x = 0; x < out_w; ++x) column[x] = x * width / out_w;

    for (int y = 0; y < out_h; ++y) {
        int row = y * height / out_h;
        const uint8_t *luma = picture->planes[0] + (ptrdiff_t)row * picture->stride[0];
        const uint8_t *u = picture->planes[1] + (ptrdiff_t)(row / 2) * picture->stride[1];
        const uint8_t *v = picture->planes[2] + (ptrdiff_t)(row / 2) * picture->stride[2];
        uint32_t *target = pixels + (y + y0) * VIDEO_WIDTH + x0;
        for (int x = 0; x < out_w; ++x) {
            int sx = column[x], cb = u[sx / 2] - 128, cr = v[sx / 2] - 128;
            int yy = picture->full_range ? 256 * luma[sx] : 298 * (luma[sx] - 16);
            uint32_t r = clamp8((yy + (picture->full_range ? 403 : 459) * cr + 128) >> 8);
            uint32_t g = clamp8((yy - (picture->full_range ? 48 : 55) * cb -
                                 (picture->full_range ? 120 : 136) * cr + 128) >> 8);
            uint32_t b = clamp8((yy + (picture->full_range ? 475 : 541) * cb + 128) >> 8);
            target[x] = 0xff000000u | (b << 16) | (g << 8) | r;
        }
    }
    if (show(output, candidate) < 0) return -1;
    session->last_buffer = candidate;
    if (pts >= 0) session->position = pts;
    return 0;
}

static int software_audio(void *context, const int16_t *stereo, int samples, int64_t pts) {
    SoftwareSession *session = context;
    if (software_pace(session, pts)) return 1;
    AvAudioFrame frame = {
        .data = (const uint8_t *)stereo,
        .detail.audio = {.channels = 2, .rate = OUTPUT_RATE, .size = (uint32_t)samples * 4}
    };
    output_audio(session->audio_port, &session->grain, &frame);
    return 0;
}

static enum PlaybackResult play_software(const PlaybackOutput *output, const char *path) {
    show(output, output->first_screen + PLAYBACK_LOADING);
    sceAudioOutInit();
    SoftwareSession session = {
        .output = output,
        .buttons = UINT32_MAX,
        .first_buffer = output->first_screen + PLAYBACK_SCREEN_COUNT,
        .last_buffer = -1,
        .audio_port = sceAudioOutOpen(output->user, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0,
                                     GRAIN, OUTPUT_RATE, ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO)
    };
    SoftwareOutput callbacks = {&session, software_control, software_video,
                                session.audio_port >= 0 ? software_audio : NULL};
    int result = software_decode(path, &callbacks);
    if (session.audio_port >= 0) sceAudioOutClose(session.audio_port);
    if (result < 0) {
        sceKernelDebugOutText(0, "[Orbis Cinema] software playback: %d\n", result);
        return PLAYBACK_SOFTWARE_ERROR;
    }
    return PLAYBACK_DONE;
}

enum PlaybackResult play_native(const PlaybackOutput *output, enum PlaybackSource source) {
    char path[PATH_SIZE];
    if (source == PLAY_TEST_CLIP)
        return play_software(output, "/app0/assets/test.mp4");
    if (source == PLAY_TEST_AVPLAYER)
        return play_avplayer(output, "/app0/assets/test.mp4", source);
    if (source == PLAY_FROM_NETWORK) {
        if (!find_network_source(path)) return PLAYBACK_MISSING;
        return play_avplayer(output, path, source);
    }
    enum PlaybackResult discovery = find_usb_movie(path);
    if (discovery != PLAYBACK_DONE) return discovery;
    enum PlaybackResult result = play_avplayer(output, path, source);
    if (result >= PLAYBACK_INIT_ERROR) return play_software(output, path);
    return result;
}
