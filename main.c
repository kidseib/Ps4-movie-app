#include "browser.h"
#include "player_server.h"
#include <orbis/Pad.h>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>
#include <stdio.h>
#include <string.h>

enum { WIDTH = 1280, HEIGHT = 720 };
enum { CNO, FLI, DIRECT_VIDEO, CNO_CLASSIC, FMHY, SOURCE_COUNT };
enum { DEFAULT_MODE = 1, CUSTOM_MODE = 2 };
enum { EXIT_CONTROL = 1, RELOAD_CONTROL = 2, BACK_CONTROL = 4, FORWARD_CONTROL = 8 };

static const char *const urls[SOURCE_COUNT] = {
    "https://beta.cno.to/", "https://fli.cx/", PLAYER_URL,
    "https://cno.to/?classic=1", "https://fmhy.net/video"
};

static int show_browser(int user, const char *url) {
    int status = sceWebBrowserDialogInitialize();
    if (status < 0) return status;

    BrowserParams params = {0};
    params.base.size = sizeof(params.base);
    params.base.magic = (uint32_t)(ORBIS_COMMON_DIALOG_MAGIC_NUMBER + (uintptr_t)&params.base);
    params.size = sizeof(params);
    params.user = user;
    params.url = url;
    params.mode = CUSTOM_MODE;
    params.width = 1920;
    params.height = 1080;
    params.controls = EXIT_CONTROL | RELOAD_CONTROL | BACK_CONTROL | FORWARD_CONTROL;

    status = sceWebBrowserDialogOpen(&params);
    if (status < 0) {
        params.mode = DEFAULT_MODE;
        params.width = params.height = 0;
        params.controls = 0;
        status = sceWebBrowserDialogOpen(&params);
    }
    if (status >= 0) {
        OrbisCommonDialogStatus state;
        unsigned frames = 0;
        do {
            player_server_poll();
            if (++frames % 60 == 0) sceSystemServiceTickVideoPlayback();
            sceKernelUsleep(16000);
            state = sceWebBrowserDialogUpdateStatus();
        } while (state == ORBIS_COMMON_DIALOG_STATUS_RUNNING ||
                 state == ORBIS_COMMON_DIALOG_STATUS_INITIALIZED);
        if (state == ORBIS_COMMON_DIALOG_STATUS_FINISHED) {
            BrowserResult result = {0};
            sceWebBrowserDialogGetResult(&result);
        }
    }
    sceWebBrowserDialogTerminate();
    return status;
}

static int open_source(int user, int source) {
    if (source == DIRECT_VIDEO && player_server_start() < 0) return -1;
    int status = show_browser(user, urls[source]);
    if (source == DIRECT_VIDEO) player_server_stop();
    return status;
}

int main(void) {
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_VIDEO_OUT);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_PAD);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NETCTL);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_COMMON_DIALOG);
    sceSysmoduleLoadModule(ORBIS_SYSMODULE_IME_DIALOG);
    const int browser_module = sceSysmoduleLoadModule(ORBIS_SYSMODULE_WEB_BROWSER_DIALOG);
    sceCommonDialogInitialize();
    sceUserServiceInitialize(NULL);
    scePadInit();

    int32_t user = -1;
    if (sceUserServiceGetInitialUser(&user) < 0 || user < 0)
        sceUserServiceGetForegroundUser(&user);
    if (user < 0) return 1;

    int pad = scePadOpen(user, 0, 0, NULL);
    if (pad < 0) return 1;
    int video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    if (video < 0) {
        scePadClose(pad);
        return 1;
    }

    const size_t frame_size = WIDTH * HEIGHT * 4u;
    const size_t alignment = 0x200000;
    const size_t memory_size = ((frame_size * (SOURCE_COUNT + 1) + alignment - 1) / alignment) * alignment;
    off_t memory_offset;
    void *memory = NULL;
    int exit_code = 1;
    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), memory_size,
                                      alignment, ORBIS_KERNEL_WB_ONION, &memory_offset) < 0)
        goto close_handles;
    if (sceKernelMapDirectMemory(&memory, memory_size, ORBIS_KERNEL_PROT_CPU_RW | ORBIS_KERNEL_PROT_GPU_RW,
                                0, memory_offset, alignment) < 0)
        goto release_memory;

    FILE *art = fopen("/app0/assets/menu.rgba", "rb");
    if (!art) goto release_memory;
    size_t frames_read = fread(memory, frame_size, SOURCE_COUNT + 1, art);
    fclose(art);
    if (frames_read != SOURCE_COUNT + 1) goto release_memory;

    void *frames[SOURCE_COUNT + 1];
    for (int i = 0; i <= SOURCE_COUNT; ++i)
        frames[i] = (uint8_t *)memory + frame_size * i;

    OrbisVideoOutBufferAttribute attribute;
    memset(&attribute, 0, sizeof(attribute));
    sceVideoOutSetBufferAttribute(&attribute, ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB,
        ORBIS_VIDEO_OUT_TILING_MODE_LINEAR, ORBIS_VIDEO_OUT_ASPECT_RATIO_16_9, WIDTH, HEIGHT, WIDTH);
    if (sceVideoOutRegisterBuffers(video, 0, frames, SOURCE_COUNT + 1, &attribute) < 0)
        goto release_memory;

    int selected = CNO;
    int visible = -1;
    int64_t flip = 1;
    uint32_t previous = UINT32_MAX;
    int error = 0;
    for (;;) {
        int frame = error ? SOURCE_COUNT : selected;
        if (visible != frame && sceVideoOutSubmitFlip(video, frame, ORBIS_VIDEO_OUT_FLIP_VSYNC, flip++) >= 0) {
            if (visible < 0) sceSystemServiceHideSplashScreen();
            visible = frame;
        }

        OrbisPadData input = {0};
        if (scePadReadState(pad, &input) >= 0 && input.connected) {
            const uint32_t pressed = input.buttons & ~previous;
            previous = input.buttons;
            if (pressed & ORBIS_PAD_BUTTON_CIRCLE) {
                if (!error) break;
                error = 0;
            } else if (!error && (pressed & ORBIS_PAD_BUTTON_LEFT)) {
                selected = (selected + SOURCE_COUNT - 1) % SOURCE_COUNT;
            } else if (!error && (pressed & ORBIS_PAD_BUTTON_RIGHT)) {
                selected = (selected + 1) % SOURCE_COUNT;
            } else if (!error && (pressed & ORBIS_PAD_BUTTON_CROSS)) {
                error = browser_module < 0 || open_source(user, selected) < 0;
                visible = -1;
                previous = UINT32_MAX;
            }
        } else {
            previous = UINT32_MAX;
        }
        sceKernelUsleep(16000);
    }
    exit_code = 0;

release_memory:
    sceVideoOutClose(video);
    sceKernelReleaseDirectMemory(memory_offset, memory_size);
    scePadClose(pad);
    return exit_code;
close_handles:
    sceVideoOutClose(video);
    scePadClose(pad);
    return exit_code;
}
