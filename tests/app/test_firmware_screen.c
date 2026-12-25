#include <string.h>

#include "check.h"
#include "default_theme.h"
#include "fake_hal.h"
#include "screens/firmware_screen.h"
#include "ui/toast.h"

enum {
    START_MS = 1000,
    LATER_MS = START_MS + TOAST_DURATION_MS + 1
};

static const char FIRMWARE_DIR[] = "/:internal/firmware";

static Toast toast;
static FirmwareRequest request;
static FirmwareScreen firmware;

static void start_empty(void)
{
    fake_hal_reset();
    toast = (Toast){0};
    request = (FirmwareRequest){0};
}

static ScreenAction press(Key key, KeyGesture gesture)
{
    return firmware.screen.handle_key(firmware.screen.context,
                                      (KeyEvent){.key = key, .gesture = gesture}, START_MS);
}

static ScreenAction tap(Key key)
{
    return press(key, KEY_GESTURE_PRESS);
}

static void open_screen(void)
{
    Screen *screen = firmware_screen_init(
        &firmware, (FirmwareConfig){.toast = &toast, .request = &request, .theme = &DEFAULT_THEME});
    ScreenAction action = firmware_screen_open(&firmware);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, action.type);
    CHECK(action.target == screen);
    screen->enter(screen->context, START_MS);
}

static int rows(void)
{
    return firmware.model.count(firmware.model.context);
}

static const char *label(int index)
{
    return firmware.model.label(firmware.model.context, index);
}

static void the_firmware_folder_is_listed(void)
{
    start_empty();
    fake_hal_add_directory_entry(FIRMWARE_DIR, "HIFIEC40.IMG", false, false);
    fake_hal_add_directory_entry(FIRMWARE_DIR, "Sub", true, false);
    fake_hal_add_directory_entry(FIRMWARE_DIR, "MINIV400.IMG", false, false);
    fake_hal_add_directory_entry(FIRMWARE_DIR, ".hidden", false, false);
    fake_hal_add_directory_entry(FIRMWARE_DIR, "Hidden.IMG", false, true);
    open_screen();
    CHECK_EQUAL(1, rows());
    CHECK_EQUAL(0, strcmp("HIFIEC40.IMG", label(0)));
}

static void the_512_mb_model_lists_only_miniv_files(void)
{
    start_empty();
    fake_hal_set_small_model(true);
    fake_hal_add_directory_entry(FIRMWARE_DIR, "HIFIEC40.IMG", false, false);
    fake_hal_add_directory_entry(FIRMWARE_DIR, "MINIV400.IMG", false, false);
    fake_hal_add_directory_entry(FIRMWARE_DIR, "hifiec90.img", false, false);
    fake_hal_add_directory_entry(FIRMWARE_DIR, "miniv898.IMG", false, false);
    open_screen();
    CHECK_EQUAL(2, rows());
    CHECK_EQUAL(0, strcmp("MINIV400.IMG", label(0)));
    CHECK_EQUAL(0, strcmp("miniv898.IMG", label(1)));
}

static void a_missing_or_empty_folder_says_so_and_does_nothing(void)
{
    start_empty();
    open_screen();
    CHECK_EQUAL(1, rows());
    CHECK_EQUAL(0, strcmp("No firmware", label(0)));
    CHECK_EQUAL(SCREEN_ACTION_NONE, tap(KEY_PLAY).type);
    CHECK(!request.requested);
    CHECK(!toast.visible);
}

static void the_first_play_asks_and_the_second_installs(void)
{
    start_empty();
    fake_hal_add_directory_entry(FIRMWARE_DIR, "HIFIEC40.IMG", false, false);
    open_screen();
    CHECK_EQUAL(SCREEN_ACTION_NONE, tap(KEY_PLAY).type);
    CHECK(!request.requested);
    CHECK(toast.visible);
    CHECK_EQUAL(0, strcmp("Play again to install", toast.text));
    CHECK_EQUAL(SCREEN_ACTION_NONE, tap(KEY_PLAY).type);
    CHECK(request.requested);
    CHECK_EQUAL(0, strcmp("/:internal/firmware/HIFIEC40.IMG", request.path));
}

static void moving_the_selection_forgets_the_first_play(void)
{
    start_empty();
    fake_hal_add_directory_entry(FIRMWARE_DIR, "HIFIEC40.IMG", false, false);
    fake_hal_add_directory_entry(FIRMWARE_DIR, "HIFIEC99.IMG", false, false);
    open_screen();
    tap(KEY_PLAY);
    tap(KEY_VOLUME_UP);
    tap(KEY_PLAY);
    CHECK(!request.requested);
    CHECK_EQUAL(0, strcmp("Play again to install", toast.text));
    tap(KEY_PLAY);
    CHECK(request.requested);
    CHECK_EQUAL(0, strcmp("/:internal/firmware/HIFIEC99.IMG", request.path));
}

static void a_faded_prompt_forgets_the_first_play(void)
{
    start_empty();
    fake_hal_add_directory_entry(FIRMWARE_DIR, "HIFIEC40.IMG", false, false);
    open_screen();
    tap(KEY_PLAY);
    toast_update(&toast, LATER_MS);
    firmware.screen.update(firmware.screen.context, LATER_MS);
    tap(KEY_PLAY);
    CHECK(!request.requested);
    CHECK(toast.visible);
}

static void the_start_up_makes_the_firmware_folder(void)
{
    start_empty();
    CHECK_EQUAL(0, fake_hal_dir_create_count());
    firmware_screen_ensure_folder();
    CHECK_EQUAL(1, fake_hal_dir_create_count());
    CHECK_EQUAL(0, strcmp(FIRMWARE_DIR, fake_hal_created_dir()));
    fake_hal_set_dir_create_fails(true);
    firmware_screen_ensure_folder();
    CHECK_EQUAL(2, fake_hal_dir_create_count());
}

static void back_leaves_the_screen(void)
{
    start_empty();
    fake_hal_add_directory_entry(FIRMWARE_DIR, "HIFIEC40.IMG", false, false);
    open_screen();
    CHECK_EQUAL(SCREEN_ACTION_POP, tap(KEY_BACK).type);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(the_firmware_folder_is_listed),
        TEST_CASE(the_512_mb_model_lists_only_miniv_files),
        TEST_CASE(a_missing_or_empty_folder_says_so_and_does_nothing),
        TEST_CASE(the_first_play_asks_and_the_second_installs),
        TEST_CASE(moving_the_selection_forgets_the_first_play),
        TEST_CASE(a_faded_prompt_forgets_the_first_play),
        TEST_CASE(back_leaves_the_screen),
        TEST_CASE(the_start_up_makes_the_firmware_folder),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
