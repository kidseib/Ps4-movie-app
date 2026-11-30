#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *planes[3];
    int stride[3];
    int width, height;
    bool full_range;
} SoftwarePicture;

typedef struct {
    void *context;
    // Negative cancels, zero continues, positive requests a seek.
    int (*control)(void *context, int64_t *seek_us);
    // Negative fails; positive interrupts delivery so control can run again.
    int (*video)(void *context, const SoftwarePicture *picture, int64_t pts_us);
    int (*audio)(void *context, const int16_t *stereo, int samples, int64_t pts_us);
} SoftwareOutput;

// 0 is end of stream or user cancellation. A negative value is a decoder error.
int software_decode(const char *path, const SoftwareOutput *output);
