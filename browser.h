#pragma once

#include <stddef.h>
#include <stdint.h>
#include <orbis/CommonDialog.h>

// OpenOrbis v0.5.4 exports the symbols with placeholder prototypes.
// The layout follows the public PStream PS4 WebBrowserDialog ABI notes.
typedef struct {
    OrbisCommonDialogBaseParam base;
    size_t size;
    int32_t mode;
    int32_t user;
    const char *url;
    void *callback;
    uint16_t width, height, x, y;
    uint32_t parts;
    uint16_t header_width, header_x, header_y, header_padding;
    uint32_t controls;
    void *ime;
    void *webview;
    uint32_t animation;
    uint8_t reserved[204];
} BrowserParams;

typedef struct {
    int32_t result;
    uint32_t padding;
    void *callback;
    uint8_t reserved[240];
} BrowserResult;

_Static_assert(sizeof(BrowserParams) == 328, "Browser parameter size");
_Static_assert(offsetof(BrowserParams, controls) == 100, "Browser controls offset");
_Static_assert(sizeof(BrowserResult) == 256, "Browser result size");

int32_t sceWebBrowserDialogInitialize(void);
int32_t sceWebBrowserDialogOpen(const BrowserParams *params);
OrbisCommonDialogStatus sceWebBrowserDialogUpdateStatus(void);
int32_t sceWebBrowserDialogGetResult(BrowserResult *result);
int32_t sceWebBrowserDialogTerminate(void);
