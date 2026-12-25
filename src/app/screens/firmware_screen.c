#include "firmware_screen.h"

#include <stddef.h>

#include "core/i18n.h"
#include "core/string_builder.h"
#include "core/volume_path.h"
#include "hal/clock.h"
#include "hal/storage.h"
#include "ui/header.h"
#include "ui/list_navigation.h"

static const char FIRMWARE_DIR[] = "/" VOLUME_INTERNAL_NAME "/firmware";

void firmware_screen_ensure_folder(void)
{
    (void)hal_dir_create(FIRMWARE_DIR);
}

static size_t text_length(const char *text)
{
    size_t length = 0;
    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static bool starts_with_prefix(const char *name, const char *prefix)
{
    for (size_t index = 0; prefix[index] != '\0'; index++) {
        char character = name[index];
        if (character >= 'a' && character <= 'z') {
            character = (char)(character - 'a' + 'A');
        }
        if (character != prefix[index]) {
            return false;
        }
    }
    return true;
}

static bool starts_with_other_model(const char *name, bool small_model)
{
    /* 512 MB model (SD NAND, small_model) installs MINIVnnn.IMG; 8 GB model installs HIFIECnn.IMG. */
    if (small_model) {
        return starts_with_prefix(name, "HIFIEC");
    }
    return starts_with_prefix(name, "MINIV");
}

static void list_firmware(FirmwareScreen *screen)
{
    HalDir dir;
    HalDirEntry entry;
    bool small_model = hal_storage_small_model();
    screen->count = 0;
    if (!hal_dir_open(&dir, FIRMWARE_DIR)) {
        return;
    }
    while (screen->count < FIRMWARE_SCREEN_ROWS && hal_dir_next(&dir, &entry)) {
        size_t length = text_length(entry.name);
        if (entry.directory || entry.hidden || entry.name[0] == '.' ||
            length >= FIRMWARE_NAME_CAPACITY || starts_with_other_model(entry.name, small_model)) {
            continue;
        }
        char *target = screen->names[screen->count];
        for (size_t index = 0; index <= length; index++) {
            target[index] = entry.name[index];
        }
        screen->count++;
    }
    hal_dir_close(&dir);
}

static int row_count(const void *context)
{
    const FirmwareScreen *screen = context;
    return screen->count > 0 ? screen->count : 1;
}

static const char *row_label(const void *context, int index)
{
    const FirmwareScreen *screen = context;
    return screen->count > 0 ? screen->names[index] : i18n_text(STR_FIRMWARE_NONE);
}

static ScreenAction choose_row(void *context, int index)
{
    FirmwareScreen *screen = context;
    if (screen->count <= 0 || screen->config.request == NULL) {
        return screen_action_none();
    }
    if (screen->chosen != index) {
        screen->chosen = index;
        if (screen->config.toast != NULL) {
            toast_show(screen->config.toast, i18n_text(STR_FIRMWARE_CONFIRM),
                       hal_clock_milliseconds());
        }
        return screen_action_none();
    }
    StringBuilder builder = string_builder_make(screen->config.request->path,
                                                sizeof screen->config.request->path);
    string_builder_append(&builder, FIRMWARE_DIR);
    string_builder_append_char(&builder, '/');
    string_builder_append(&builder, screen->names[index]);
    screen->config.request->requested = true;
    return screen_action_none();
}

static ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    FirmwareScreen *screen = context;
    ListSelection selection = {.select = choose_row, .hold = NULL, .context = screen};
    return list_navigation_handle(&screen->list, event, now_ms, selection);
}

static void enter(void *context, uint32_t now_ms)
{
    FirmwareScreen *screen = context;
    screen->now_ms = now_ms;
    list_view_select(&screen->list, 0, now_ms);
}

static void update(void *context, uint32_t now_ms)
{
    FirmwareScreen *screen = context;
    screen->now_ms = now_ms;
    if (screen->chosen >= 0 &&
        (screen->list.selected != screen->chosen ||
         (screen->config.toast != NULL && !screen->config.toast->visible))) {
        screen->chosen = -1;
    }
}

static void draw(void *context, Canvas *canvas)
{
    const FirmwareScreen *screen = context;
    const Theme *theme = screen->config.theme;
    header_draw(canvas, theme, screen->screen.title);
    list_view_draw(&screen->list, canvas, theme_content_area(theme), screen->now_ms);
}

Screen *firmware_screen_init(FirmwareScreen *screen, FirmwareConfig config)
{
    *screen = (FirmwareScreen){.config = config, .chosen = -1};
    screen->model = (ListModel){.context = screen, .count = row_count, .label = row_label};
    list_view_init(&screen->list, &screen->model, config.theme, 0);
    screen->screen = (Screen){
        .title = i18n_text(STR_SETTINGS_FIRMWARE_SWITCH),
        .context = screen,
        .select_on_press = true,
        .enter = enter,
        .handle_key = handle_key,
        .update = update,
        .draw = draw,
    };
    return &screen->screen;
}

ScreenAction firmware_screen_open(void *context)
{
    FirmwareScreen *screen = context;
    list_firmware(screen);
    screen->chosen = -1;
    return screen_action_push(&screen->screen);
}
