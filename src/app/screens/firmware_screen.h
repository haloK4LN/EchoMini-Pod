#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ui/list_view.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include "ui/toast.h"

enum {
    FIRMWARE_SCREEN_ROWS = 8,
    FIRMWARE_NAME_CAPACITY = 64,
    FIRMWARE_PATH_CAPACITY = 96
};

typedef struct FirmwareRequest {
    bool requested;
    char path[FIRMWARE_PATH_CAPACITY];
} FirmwareRequest;

typedef struct FirmwareConfig {
    Toast *toast;
    FirmwareRequest *request;
    const Theme *theme;
} FirmwareConfig;

typedef struct FirmwareScreen FirmwareScreen;

struct FirmwareScreen {
    Screen screen;
    FirmwareConfig config;
    ListModel model;
    ListView list;
    uint32_t now_ms;
    int count;
    int chosen;
    char names[FIRMWARE_SCREEN_ROWS][FIRMWARE_NAME_CAPACITY];
};

Screen *firmware_screen_init(FirmwareScreen *screen, FirmwareConfig config);
ScreenAction firmware_screen_open(void *context);
void firmware_screen_ensure_folder(void);
