#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "check.h"
#include "library/embedded_lyrics.h"
#include "memory_source.h"

enum {
    CAPTURE = 512
};

typedef struct Capture {
    char bytes[CAPTURE];
    uint32_t length;
    uint32_t calls;
} Capture;

static void capture_bytes(void *context, const char *bytes, uint32_t length)
{
    Capture *capture = context;
    capture->calls++;
    for (uint32_t index = 0; index < length && capture->length < CAPTURE - 1; index++) {
        capture->bytes[capture->length++] = bytes[index];
    }
    capture->bytes[capture->length] = '\0';
}

static void put(uint8_t *buffer, uint32_t at, const char *text)
{
    for (uint32_t index = 0; text[index] != '\0'; index++) {
        buffer[at + index] = (uint8_t)text[index];
    }
}

static void put_u32(uint8_t *buffer, uint32_t at, uint32_t value)
{
    for (uint32_t index = 0; index < 4; index++) {
        buffer[at + index] = (uint8_t)(value >> (8 * index));
    }
}

static void put_u32_be(uint8_t *buffer, uint32_t at, uint32_t value)
{
    for (uint32_t index = 0; index < 4; index++) {
        buffer[at + index] = (uint8_t)(value >> (8 * (3 - index)));
    }
}

static void synchsafe(uint8_t *buffer, uint32_t at, uint32_t value)
{
    buffer[at] = (uint8_t)((value >> 21) & 0x7F);
    buffer[at + 1] = (uint8_t)((value >> 14) & 0x7F);
    buffer[at + 2] = (uint8_t)((value >> 7) & 0x7F);
    buffer[at + 3] = (uint8_t)(value & 0x7F);
}

// ID3v2.3 tag with a single USLT frame: encoding 0 (Latin-1), language "und", empty
// description, then the lyrics text.
static uint32_t build_mp3(uint8_t *file)
{
    const char *text = "[00:00.00]Hello\n[00:01.00]Second";
    uint32_t text_length = (uint32_t)strlen(text);
    uint32_t body_length = 1 + 3 + 1 + text_length; // encoding + language + terminator + text
    uint32_t frame_length = 10 + body_length;
    uint32_t tag_length = frame_length;

    put(file, 0, "ID3");
    file[3] = 3;
    file[4] = 0;
    file[5] = 0;
    synchsafe(file, 6, tag_length);
    put(file, 10, "USLT");
    put_u32_be(file, 14, body_length);
    file[18] = 0;
    file[19] = 0;
    file[20] = 0; // Latin-1 encoding
    put(file, 21, "und");
    file[24] = 0; // empty description terminator
    put(file, 25, text);
    return 10 + tag_length;
}

static uint32_t build_flac(uint8_t *file)
{
    const char *entry = "LYRICS=[00:00.00]One\n[00:02.00]Two";
    uint32_t entry_length = (uint32_t)strlen(entry);
    uint32_t comment_length = 4 + 4 + 4 + entry_length; // vendor length + count + entry

    put(file, 0, "fLaC");
    // Block 4 (VORBIS_COMMENT), last block flag set.
    file[4] = 0x84;
    file[5] = (uint8_t)(comment_length >> 16);
    file[6] = (uint8_t)(comment_length >> 8);
    file[7] = (uint8_t)comment_length;
    put_u32(file, 8, 0); // empty vendor string
    put_u32(file, 12, 1); // one entry
    put_u32(file, 16, entry_length);
    put(file, 20, entry);
    return 8 + comment_length;
}

static uint32_t build_mp4(uint8_t *file)
{
    const char *text = "Mp4 line";
    uint32_t text_length = (uint32_t)strlen(text);
    // ftyp (8+8), moov > udta > meta (4-byte header) > ilst > ©lyr > data
    uint32_t data_length = 8 + 8 + text_length;
    uint32_t lyr_length = 8 + data_length;
    uint32_t ilst_length = 8 + lyr_length;
    uint32_t meta_length = 8 + 4 + ilst_length;
    uint32_t udta_length = 8 + meta_length;
    uint32_t moov_length = 8 + udta_length;
    uint32_t ftyp_length = 16;
    uint32_t at = 0;

    put_u32_be(file, at, ftyp_length);
    put(file, at + 4, "ftyp");
    put(file, at + 8, "M4A ");
    at += ftyp_length;

    put_u32_be(file, at, moov_length);
    put(file, at + 4, "moov");
    at += 8;

    put_u32_be(file, at, udta_length);
    put(file, at + 4, "udta");
    at += 8;

    put_u32_be(file, at, meta_length);
    put(file, at + 4, "meta");
    at += 8;
    at += 4; // full box version/flags

    put_u32_be(file, at, ilst_length);
    put(file, at + 4, "ilst");
    at += 8;

    put_u32_be(file, at, lyr_length);
    file[at + 4] = 0xA9;
    put(file, at + 5, "lyr");
    at += 8;

    put_u32_be(file, at, data_length);
    put(file, at + 4, "data");
    put_u32_be(file, at + 8, 1); // UTF-8
    put_u32_be(file, at + 12, 0);
    put(file, at + 16, text);
    return at + 16 + text_length;
}

static void mp3_uslt_lyrics_are_read(void)
{
    uint8_t file[256];
    uint32_t size = build_mp3(file);
    MemorySource memory = {.bytes = file, .size = size};
    Capture capture = {0};
    bool any = embedded_lyrics_read(memory_source(&memory), size, TAG_FORMAT_MP3, capture_bytes,
                                    &capture);
    CHECK(any);
    CHECK_EQUAL(0, strcmp("[00:00.00]Hello\n[00:01.00]Second", capture.bytes));
}

static void flac_vorbis_lyrics_are_read(void)
{
    uint8_t file[256];
    uint32_t size = build_flac(file);
    MemorySource memory = {.bytes = file, .size = size};
    Capture capture = {0};
    bool any = embedded_lyrics_read(memory_source(&memory), size, TAG_FORMAT_FLAC, capture_bytes,
                                    &capture);
    CHECK(any);
    CHECK_EQUAL(0, strcmp("[00:00.00]One\n[00:02.00]Two", capture.bytes));
}

static void mp4_lyrics_are_read(void)
{
    uint8_t file[256];
    uint32_t size = build_mp4(file);
    MemorySource memory = {.bytes = file, .size = size};
    Capture capture = {0};
    bool any = embedded_lyrics_read(memory_source(&memory), size, TAG_FORMAT_MP4, capture_bytes,
                                    &capture);
    CHECK(any);
    CHECK_EQUAL(0, strcmp("Mp4 line", capture.bytes));
}

static void a_file_without_lyrics_reports_none(void)
{
    uint8_t file[256];
    uint32_t size = build_flac(file);
    // Remove the LYRICS key by truncating the entry to a title-like name.
    put(file, 20, "TITLE");
    MemorySource memory = {.bytes = file, .size = size};
    Capture capture = {0};
    bool any = embedded_lyrics_read(memory_source(&memory), size, TAG_FORMAT_FLAC, capture_bytes,
                                    &capture);
    CHECK(!any);
    CHECK_EQUAL(0, capture.length);
}

static void the_extension_picks_the_format(void)
{
    CHECK_EQUAL(TAG_FORMAT_MP3, embedded_lyrics_format_for_name("/Music/a.MP3"));
    CHECK_EQUAL(TAG_FORMAT_FLAC, embedded_lyrics_format_for_name("a.flac"));
    CHECK_EQUAL(TAG_FORMAT_OGG, embedded_lyrics_format_for_name("a.opus"));
    CHECK_EQUAL(TAG_FORMAT_MP4, embedded_lyrics_format_for_name("a.m4b"));
    CHECK_EQUAL(TAG_FORMAT_UNKNOWN, embedded_lyrics_format_for_name("cover.jpg"));
    CHECK_EQUAL(TAG_FORMAT_UNKNOWN, embedded_lyrics_format_for_name("noext"));
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(mp3_uslt_lyrics_are_read),
        TEST_CASE(flac_vorbis_lyrics_are_read),
        TEST_CASE(mp4_lyrics_are_read),
        TEST_CASE(a_file_without_lyrics_reports_none),
        TEST_CASE(the_extension_picks_the_format),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
