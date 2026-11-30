#pragma once

#include <stdint.h>

enum { VIDEO_WIDTH = 1280, VIDEO_HEIGHT = 720 };

enum PlaybackScreen {
    PLAYBACK_OPENING,
    PLAYBACK_BUFFERING,
    PLAYBACK_PAUSED,
    PLAYBACK_SCREEN_COUNT
};

enum PlaybackResult {
    PLAYBACK_DONE,
    PLAYBACK_MISSING,
    PLAYBACK_ERROR
};

typedef struct {
    int user;
    int pad;
    int video;
    int first_screen;
    void **frames;
    int64_t *flip;
} PlaybackOutput;

enum PlaybackResult play_native(const PlaybackOutput *output, int network);
