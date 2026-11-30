#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// OpenOrbis 0.5.4 exports these symbols with placeholder prototypes.
// Layout and return types follow the public shadPS4 AvPlayer ABI declarations.
typedef struct AvPlayer *AvHandle;

typedef struct {
    struct {
        void *context;
        void *(*allocate)(void *, uint32_t, uint32_t);
        void (*deallocate)(void *, void *);
        void *(*allocate_texture)(void *, uint32_t, uint32_t);
        void (*deallocate_texture)(void *, void *);
    } memory;
    struct {
        void *context;
        int32_t (*open)(void *, const char *);
        int32_t (*close)(void *);
        int32_t (*read_at)(void *, uint8_t *, uint64_t, uint32_t);
        uint64_t (*size)(void *);
    } files;
    struct {
        void *context;
        void (*notify)(void *, int32_t, int32_t, void *);
    } events;
    uint32_t debug;
    uint32_t priority;
    int32_t buffers;
    bool autostart;
    const char *language;
} AvInit;

typedef struct {
    const uint8_t *data;
    uint32_t reserved;
    uint64_t timestamp;
    union {
        uint8_t raw[16];
        struct {
            uint16_t channels;
            uint16_t reserved;
            uint32_t rate;
            uint32_t size;
        } audio;
    } detail;
} AvAudioFrame;

typedef struct {
    const uint8_t *data;
    uint32_t reserved;
    uint64_t timestamp;
    union {
        uint8_t raw[80];
        struct {
            uint32_t width, height;
            float aspect;
            uint8_t language[4];
            uint32_t frame_rate, left, right, top, bottom, pitch;
            uint8_t luma_bits, chroma_bits, full_range;
        } video;
    } detail;
} AvVideoFrame;

typedef struct {
    const uint8_t *data;
    uint32_t reserved;
    uint64_t timestamp;
    uint32_t width, height;
    float aspect;
    uint8_t language[4];
} AvBasicVideoFrame;

typedef struct {
    uint32_t type, reserved;
    uint8_t details[16];
    uint64_t duration, start;
} AvStream;

enum { AV_STREAM_VIDEO = 0, AV_STREAM_AUDIO = 1, AV_EVENT_READY = 2 };
_Static_assert(sizeof(AvBasicVideoFrame) == 40 && sizeof(AvStream) == 40, "AvPlayer stream ABI");

_Static_assert(sizeof(AvInit) == 120 && offsetof(AvInit, language) == 112, "AvPlayer init ABI");
_Static_assert(sizeof(AvAudioFrame) == 40 && offsetof(AvAudioFrame, timestamp) == 16, "AvPlayer audio ABI");
_Static_assert(sizeof(AvVideoFrame) == 104 && offsetof(AvVideoFrame, detail.video.pitch) == 60, "AvPlayer video ABI");

AvHandle sceAvPlayerInit(AvInit *init);
int32_t sceAvPlayerAddSource(AvHandle player, const char *path);
int32_t sceAvPlayerClose(AvHandle player);
int32_t sceAvPlayerPause(AvHandle player);
int32_t sceAvPlayerResume(AvHandle player);
int32_t sceAvPlayerJumpToTime(AvHandle player, uint64_t milliseconds);
uint64_t sceAvPlayerCurrentTime(AvHandle player);
bool sceAvPlayerIsActive(AvHandle player);
bool sceAvPlayerGetVideoDataEx(AvHandle player, AvVideoFrame *frame);
bool sceAvPlayerGetAudioData(AvHandle player, AvAudioFrame *frame);

int32_t sceAvPlayerStreamCount(AvHandle player);
int32_t sceAvPlayerGetStreamInfo(AvHandle player, uint32_t index, AvStream *stream);
int32_t sceAvPlayerEnableStream(AvHandle player, uint32_t index);
int32_t sceAvPlayerStart(AvHandle player);
bool sceAvPlayerGetVideoData(AvHandle player, AvBasicVideoFrame *frame);
