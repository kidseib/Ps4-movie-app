#pragma once

#include <stdint.h>

enum { VIDEO_WIDTH = 1280, VIDEO_HEIGHT = 720 };

enum PlaybackScreen {
    PLAYBACK_LOADING,
    PLAYBACK_PAUSED,
    PLAYBACK_SCREEN_COUNT
};

enum PlaybackResult {
    PLAYBACK_DONE,
    PLAYBACK_MISSING,
    PLAYBACK_NO_USB,
    PLAYBACK_INIT_ERROR,
    PLAYBACK_SOURCE_ERROR,
    PLAYBACK_FRAME_ERROR,
    PLAYBACK_LAYOUT_ERROR,
    PLAYBACK_OUTPUT_ERROR,
    PLAYBACK_READY_ERROR,
    PLAYBACK_START_ERROR,
    PLAYBACK_SOFTWARE_ERROR
};

typedef struct {
    int user;
    int pad;
    int video;
    int first_screen;
    void **frames;
    int64_t *flip;
} PlaybackOutput;

enum PlaybackSource { PLAY_FROM_USB, PLAY_FROM_NETWORK, PLAY_TEST_CLIP, PLAY_TEST_AVPLAYER };

enum PlaybackResult play_native(const PlaybackOutput *output, enum PlaybackSource source);
