#include "software_decode.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libswresample/swresample.h>

typedef struct {
    AVCodecContext *decoder;
    AVStream *stream;
} Track;

typedef struct {
    const SoftwareOutput *output;
    AVFrame *frame;
    SwrContext *resampler;
    int16_t audio[8192 * 2];
    int64_t origin;
    int64_t discard_before;
    bool video_delivered;
} DecodeState;

static int open_track(AVFormatContext *format, enum AVMediaType type, Track *track) {
    const AVCodec *codec = NULL;
    int index = av_find_best_stream(format, type, -1, -1, &codec, 0);
    if (index < 0) return index;
    AVStream *stream = format->streams[index];
    AVCodecContext *decoder = avcodec_alloc_context3(codec);
    if (!decoder) return AVERROR(ENOMEM);
    int result = avcodec_parameters_to_context(decoder, stream->codecpar);
    if (result >= 0) result = avcodec_open2(decoder, codec, NULL);
    if (result < 0) {
        avcodec_free_context(&decoder);
        return result;
    }
    *track = (Track){decoder, stream};
    return 0;
}

static int deliver_audio(DecodeState *state, AVFrame *frame, int64_t pts) {
    if (!state->output->audio) return 0;
    if (!state->resampler) {
        AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
        int rc = swr_alloc_set_opts2(&state->resampler, &stereo, AV_SAMPLE_FMT_S16, 48000,
                                    &frame->ch_layout, frame->format, frame->sample_rate, 0, NULL);
        if (rc < 0) return rc;
        rc = swr_init(state->resampler);
        if (rc < 0) return rc;
    }
    uint8_t *target = (uint8_t *)state->audio;
    int samples = swr_convert(state->resampler, &target, 8192,
                              (const uint8_t **)frame->extended_data, frame->nb_samples);
    if (samples <= 0) return samples;
    return state->output->audio(state->output->context, state->audio, samples, pts);
}

static int drain_track(DecodeState *state, const Track *track) {
    int rc;
    while ((rc = avcodec_receive_frame(track->decoder, state->frame)) >= 0) {
        AVFrame *frame = state->frame;
        int64_t pts = frame->best_effort_timestamp;
        if (pts != AV_NOPTS_VALUE)
            pts = av_rescale_q(pts, track->stream->time_base, AV_TIME_BASE_Q) - state->origin;
        int result = 0;
        if (pts == AV_NOPTS_VALUE || pts >= state->discard_before) {
            if (track->decoder->codec_type == AVMEDIA_TYPE_AUDIO) {
                result = deliver_audio(state, frame, pts);
            } else if (frame->format == AV_PIX_FMT_YUV420P || frame->format == AV_PIX_FMT_YUVJ420P) {
                SoftwarePicture picture = {
                    {frame->data[0], frame->data[1], frame->data[2]},
                    {frame->linesize[0], frame->linesize[1], frame->linesize[2]},
                    frame->width, frame->height,
                    frame->color_range == AVCOL_RANGE_JPEG || frame->format == AV_PIX_FMT_YUVJ420P
                };
                result = state->output->video(state->output->context, &picture, pts);
                if (!result) state->video_delivered = true;
            } else {
                result = AVERROR(ENOSYS);
            }
        }
        av_frame_unref(frame);
        if (result) return result;
    }
    return rc == AVERROR(EAGAIN) || rc == AVERROR_EOF ? 0 : rc;
}

static int decode_packet(DecodeState *state, const Track *track, const AVPacket *packet) {
    int rc = avcodec_send_packet(track->decoder, packet);
    if (rc == AVERROR(EAGAIN)) {
        rc = drain_track(state, track);
        if (rc) return rc;
        rc = avcodec_send_packet(track->decoder, packet);
    }
    if (rc == AVERROR_EOF) return 0;
    return rc < 0 ? rc : drain_track(state, track);
}

int software_decode(const char *path, const SoftwareOutput *output) {
    AVFormatContext *format = NULL;
    AVPacket *packet = NULL;
    Track video = {0}, audio = {0};
    DecodeState state = {.output = output, .discard_before = INT64_MIN};
    int result = avformat_open_input(&format, path, av_find_input_format("mov"), NULL);
    if (result < 0) goto done;
    result = avformat_find_stream_info(format, NULL);
    if (result < 0) goto done;
    result = open_track(format, AVMEDIA_TYPE_VIDEO, &video);
    if (result < 0) goto done;
    if (output->audio) open_track(format, AVMEDIA_TYPE_AUDIO, &audio);
    if (format->start_time != AV_NOPTS_VALUE) state.origin = format->start_time;
    packet = av_packet_alloc();
    state.frame = av_frame_alloc();
    if (!packet || !state.frame) {
        result = AVERROR(ENOMEM);
        goto done;
    }

    for (;;) {
        int64_t seek_us = 0;
        int action = output->control(output->context, &seek_us);
        if (action < 0) {
            result = 0;
            break;
        }
        if (action > 0 && av_seek_frame(format, -1, seek_us + state.origin, AVSEEK_FLAG_BACKWARD) >= 0) {
            avcodec_flush_buffers(video.decoder);
            if (audio.decoder) avcodec_flush_buffers(audio.decoder);
            swr_free(&state.resampler);
            state.discard_before = seek_us;
        }
        result = av_read_frame(format, packet);
        if (result == AVERROR_EOF) {
            result = decode_packet(&state, &video, NULL);
            if (!result && audio.decoder) result = decode_packet(&state, &audio, NULL);
            if (result > 0) continue;
            if (!result && !state.video_delivered) result = AVERROR_INVALIDDATA;
            break;
        }
        if (result < 0) break;
        const Track *track = NULL;
        if (packet->stream_index == video.stream->index) track = &video;
        else if (audio.decoder && packet->stream_index == audio.stream->index) track = &audio;
        result = track ? decode_packet(&state, track, packet) : 0;
        av_packet_unref(packet);
        if (result < 0) break;
    }

done:
    swr_free(&state.resampler);
    av_frame_free(&state.frame);
    av_packet_free(&packet);
    avcodec_free_context(&audio.decoder);
    avcodec_free_context(&video.decoder);
    avformat_close_input(&format);
    return result;
}
