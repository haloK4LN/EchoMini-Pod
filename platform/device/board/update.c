#include "usb_session.h"

#include <stddef.h>

#include "app/app.h"
#include "app/update_record.h"
#include "board.h"
#include "core/i18n.h"
#include "core/string_builder.h"
#include "device/fat.h"
#include "device/updater.h"
#include "emmc.h"
#include "hal/clock.h"
#include "hal/system.h"
#include "storage_reset.h"

enum {
    MESSAGE_CAPACITY = 128,
    PERCENT_CAPACITY = 8,
    PERCENT_STEP = 5,
    PERCENT = 100,
    HIGHEST_NUMBER = 97,
    SMALL_MODEL_HIGHEST_NUMBER = 999,
    HUNDREDS_AT = 6,
    TENS_AT = 7,
    UNITS_AT = 8,
    SECTORS_PER_MIB = 2048,
    TEST_SLOT_MIB = 30,
    RESTART_NOTICE_MS = 1200
};

static const char UPDATE_TEMPLATE[] = "/HIFIEC00.IMG";
static const char SMALL_MODEL_TEMPLATE[] = "/MINIV000.IMG";
static const char MODEL_UPDATE[] = "/ECHOMINI.IMG";
#ifdef ECHO_BOARD_NEO
static const char NEO_TEMPLATE[] = "/DP3_V000.IMG";
static const char RETURN_NEO_IMAGE[] = "/DP3_V998.IMG";
#else
static const char RETURN_SMALL_MODEL[] = "/MINIV898.IMG";
static const char RETURN_IMAGE[] = "/HIFIEC90.IMG";
#endif
static char update_path[sizeof UPDATE_TEMPLATE];
static const char *install_title;

static FatVolume volume;
static FatFile file;
static FatFile return_file;
static uint32_t last_percent;
static UsbShared *shared;

static bool read_update(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    (void)context;
    return fat_read(&volume, &file, offset, buffer, length);
}

static void show_percent(uint32_t percent)
{
    char text[MESSAGE_CAPACITY];
    StringBuilder builder = string_builder_make(text, sizeof text);
    char number[PERCENT_CAPACITY];
    StringBuilder digits = string_builder_make(number, sizeof number);
    string_builder_append_unsigned(&digits, percent);
    const char *arguments[] = {number};
    i18n_format(&builder, STR_UPDATE_DONT_UNPLUG, arguments, 1);
    app_show_notice(install_title, text);
    board_display_service();
}

static void report(void *context, uint32_t done, uint32_t total)
{
    (void)context;
    uint32_t percent = done * PERCENT / total;
    if (percent >= last_percent + PERCENT_STEP) {
        last_percent = percent;
        show_percent(percent);
    }
}

static bool open_highest_small_model(void)
{
    for (size_t index = 0; index < sizeof SMALL_MODEL_TEMPLATE; index++) {
        update_path[index] = SMALL_MODEL_TEMPLATE[index];
    }
    for (int number = SMALL_MODEL_HIGHEST_NUMBER; number >= 0; number--) {
        update_path[HUNDREDS_AT] = (char)('0' + number / 100);
        update_path[TENS_AT] = (char)('0' + number / 10 % 10);
        update_path[UNITS_AT] = (char)('0' + number % 10);
        if (fat_open(&volume, update_path, &file)) {
            return true;
        }
    }
    return false;
}

#ifdef ECHO_BOARD_NEO
static bool open_highest_neo(void)
{
    _Static_assert(sizeof NEO_TEMPLATE == sizeof UPDATE_TEMPLATE, "same length");
    for (size_t index = 0; index < sizeof NEO_TEMPLATE; index++) {
        update_path[index] = NEO_TEMPLATE[index];
    }
    for (int number = SMALL_MODEL_HIGHEST_NUMBER; number >= 0; number--) {
        update_path[HUNDREDS_AT] = (char)('0' + number / 100);
        update_path[TENS_AT] = (char)('0' + number / 10 % 10);
        update_path[UNITS_AT] = (char)('0' + number % 10);
        if (fat_open(&volume, update_path, &file)) {
            return true;
        }
    }
    return false;
}
#endif

static bool open_highest_numbered(bool small_model)
{
#ifdef ECHO_BOARD_NEO
    (void)small_model;
    return open_highest_neo();
#endif
    _Static_assert(sizeof MODEL_UPDATE == sizeof UPDATE_TEMPLATE, "same length");
    _Static_assert(sizeof SMALL_MODEL_TEMPLATE == sizeof UPDATE_TEMPLATE, "same length");
    for (size_t index = 0; index < sizeof MODEL_UPDATE; index++) {
        update_path[index] = MODEL_UPDATE[index];
    }
    if (fat_open(&volume, update_path, &file)) {
        return true;
    }
    if (small_model) {
        return open_highest_small_model();
    }
    for (size_t index = 0; index < sizeof UPDATE_TEMPLATE; index++) {
        update_path[index] = UPDATE_TEMPLATE[index];
    }
    for (int number = HIGHEST_NUMBER; number >= 0; number--) {
        update_path[TENS_AT] = (char)('0' + number / 10);
        update_path[UNITS_AT] = (char)('0' + number % 10);
        if (fat_open(&volume, update_path, &file)) {
            return true;
        }
    }
    return false;
}

static bool open_update(UpdateStorage *storage)
{
    EmmcInfo info;
    BlockDevice device = {emmc_volume_read, NULL, emmc_volume_write};
    if (!emmc_start(&info) || !fat_mount(&volume, device) || !open_highest_numbered(info.sd_nand)) {
        return false;
    }
    *storage = (UpdateStorage){emmc_read,
                               emmc_write,
                               NULL,
                               info.layout.slot_1,
                               info.layout.slot_2,
                               info.layout.slot_sectors,
                               info.layout.firmware_end - info.layout.slot_1,
                               info.sd_nand};
#ifdef ECHO_TEST_SLOT_1_RESTORE
    storage->slot_sectors = TEST_SLOT_MIB * SECTORS_PER_MIB;
#endif
    return true;
}

static bool open_firmware(UpdateStorage *storage, const char *path)
{
    EmmcInfo info;
    BlockDevice device = {emmc_volume_read, NULL, emmc_volume_write};
    if (!emmc_start(&info) || !fat_mount(&volume, device) || !fat_open(&volume, path, &file)) {
        return false;
    }
    *storage = (UpdateStorage){emmc_read,
                               emmc_write,
                               NULL,
                               info.layout.slot_1,
                               info.layout.slot_2,
                               info.layout.slot_sectors,
                               info.layout.firmware_end - info.layout.slot_1,
                               info.sd_nand};
#ifdef ECHO_TEST_SLOT_1_RESTORE
    storage->slot_sectors = TEST_SLOT_MIB * SECTORS_PER_MIB;
#endif
    return true;
}

static HalUpdateRecord outcome(HalUpdateResult result, uint8_t detail)
{
    HalUpdateRecord record = {.result = result, .detail = detail, .emmc_status = 0};
    record.emmc_replied = emmc_status(&record.emmc_status);
    return record;
}

static void remember(HalUpdateRecord record)
{
    board_start_record_update(record);
    if (usb_session_card_changed()) {
        storage_reset();
    }
    (void)update_record_save(record);
}

static void install(const UpdateFile *update, const UpdateStorage *storage, bool stock)
{
    install_title = i18n_text(stock ? STR_UPDATE_INSTALLING_FIIO : STR_UPDATE_INSTALLING);
    last_percent = 0;
    show_percent(0);
    if (shared != NULL) {
        shared->flash_rewritten = true;
    }
    bool installed = updater_install(update, storage, (UpdateProgress){report, NULL});
    remember(outcome(installed ? HAL_UPDATE_INSTALLED : HAL_UPDATE_FAILED, (uint8_t)last_percent));
    if (installed) {
        if (shared != NULL) {
            fat_delete(&volume, update_path);
        }
        app_show_notice(i18n_text(stock ? STR_UPDATE_FIIO_INSTALLED : STR_UPDATE_INSTALLED),
                        i18n_text(STR_RESCAN_RESTART_NEEDED));
        uint32_t started = hal_clock_milliseconds();
        while (hal_clock_milliseconds() - started < RESTART_NOTICE_MS) {
            board_display_service();
        }
        hal_system_reboot();
    }
    app_show_notice(i18n_text(STR_UPDATE_FAILED), i18n_text(STR_UPDATE_RETRY));
    board_wait_for_key();
}

void update_after_usb(UsbShared *state)
{
    UpdateStorage storage;
    shared = state;
    if (!open_update(&storage)) {
        return;
    }
    _Static_assert(UPDATER_SCRATCH_WORDS * 4 <= 64 * 512, "the USB write buffer holds the scratch");
    updater_use_scratch(usb_session_buffer());
    UpdateFile update = {read_update, file.size, NULL};
    const char *name = update_path + 1;
    char text[MESSAGE_CAPACITY];
    StringBuilder builder = string_builder_make(text, sizeof text);
    const char *arguments[] = {name};
    i18n_format(&builder, STR_UPDATE_CHECKING, arguments, 1);
    app_show_notice(i18n_text(STR_UPDATE_TITLE), text);
    install(&update, &storage, file.size == UPDATER_STOCK_IMAGE_SIZE);
}

static bool write_return_chunk(void *context, uint32_t offset, const void *bytes, uint32_t length)
{
    (void)context;
    return fat_write(&volume, &return_file, offset, bytes, length);
}

static bool save_return_image(const UpdateStorage *storage)
{
#ifdef ECHO_BOARD_NEO
    const char *path = RETURN_NEO_IMAGE;
#else
    const char *path = storage->small_model ? RETURN_SMALL_MODEL : RETURN_IMAGE;
#endif
    FatReserveResult reserved = fat_reserve(&volume, path, UPDATER_IMAGE_SIZE);
    if (reserved != FAT_RESERVE_CREATED && reserved != FAT_RESERVE_EXISTS) {
        return false;
    }
    if (!fat_open(&volume, path, &return_file) || return_file.size != UPDATER_IMAGE_SIZE) {
        return false;
    }
    return updater_export_image(storage, write_return_chunk, NULL);
}

static bool name_starts(const char *name, const char *prefix)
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

static bool wrong_model_image(const char *path, bool small_model)
{
    /* 512 MB model (SD NAND, small_model) takes MINIVnnn.IMG; 8 GB model takes HIFIECnn.IMG. */
    const char *name = path;
    for (const char *cursor = path; *cursor != '\0'; cursor++) {
        if (*cursor == '/') {
            name = cursor + 1;
        }
    }
    return name_starts(name, small_model ? "HIFIEC" : "MINIV");
}

bool update_install_firmware(const char *path)
{
    UpdateStorage storage;
    shared = NULL;
    if (!open_firmware(&storage, path)) {
        app_show_notice(i18n_text(STR_SETTINGS_FIRMWARE_SWITCH), i18n_text(STR_UPDATE_NOT_INSTALLED));
        board_wait_for_key();
        return true;
    }
    if (wrong_model_image(path, storage.small_model)) {
        const char *name = path;
        for (const char *cursor = path; *cursor != '\0'; cursor++) {
            if (*cursor == '/') {
                name = cursor + 1;
            }
        }
        char text[MESSAGE_CAPACITY];
        StringBuilder builder = string_builder_make(text, sizeof text);
        const char *arguments[] = {name};
        i18n_format(&builder, STR_UPDATE_INVALID_IMAGE, arguments, 1);
        app_show_notice(i18n_text(STR_SETTINGS_FIRMWARE_SWITCH), text);
        board_wait_for_key();
        return true;
    }
    _Static_assert(UPDATER_SCRATCH_WORDS * 4 <= 64 * 512, "the USB write buffer holds the scratch");
    updater_use_scratch(usb_session_buffer());
    UpdateFile update = {read_update, file.size, NULL};
    app_show_notice(i18n_text(STR_SETTINGS_FIRMWARE_SWITCH), i18n_text(STR_FIRMWARE_SAVING));
    if (!save_return_image(&storage)) {
        storage_reset();
        app_show_notice(i18n_text(STR_SETTINGS_FIRMWARE_SWITCH),
                        i18n_text(STR_FIRMWARE_BACKUP_FAILED));
        board_wait_for_key();
        return true;
    }
    storage_reset();
    install(&update, &storage, file.size == UPDATER_STOCK_IMAGE_SIZE);
    storage_reset();
    return true;
}
