#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "library/track_tags.h"

// Maximum number of bytes of one embedded lyrics value that are copied to the caller.
enum {
    EMBEDDED_LYRICS_LIMIT = 32768
};

// Reads the lyrics embedded in an audio file's tags and feeds them to `sink` (for example
// `lyrics_feed`). Returns true when any lyrics bytes were delivered, so callers can tell
// "no embedded lyrics" from "embedded lyrics were applied". The sink must accept 1..length
// bytes per call and keep its own state across calls.
typedef void (*EmbeddedLyricsSink)(void *context, const char *bytes, uint32_t length);

bool embedded_lyrics_read(ByteSource source, uint32_t size, TagFormat format,
                          EmbeddedLyricsSink sink, void *context);
TagFormat embedded_lyrics_format_for_name(const char *name);
