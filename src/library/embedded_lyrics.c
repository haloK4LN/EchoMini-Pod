#include "library/embedded_lyrics.h"

#include <stddef.h>

enum {
    ID3_HEADER = 10,
    ID3_FRAME_HEADER = 10,
    ID3_FRAME_HEADER_V2 = 6,
    ID3_VALUE_CHUNK = 256,
    MP4_ATOM_HEADER = 8,
    MP4_DATA_HEADER = 8,
    MP4_META_HEADER = 4,
    VORBIS_KEY = 32,
    OGG_HEADER = 27,
    LYRICS_SEARCH_PAGES = 4
};

typedef struct LyricsSink {
    EmbeddedLyricsSink sink;
    void *context;
    bool any;
} LyricsSink;

static void deliver(LyricsSink *out, const char *bytes, uint32_t length)
{
    if (length == 0) {
        return;
    }
    out->any = true;
    out->sink(out->context, bytes, length);
}

static uint16_t le16(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | bytes[1] << 8);
}

static uint32_t le32(const uint8_t *bytes)
{
    return (uint32_t)le16(bytes) | (uint32_t)le16(bytes + 2) << 16;
}

static uint32_t be32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 |
           bytes[3];
}

static bool read_bytes(const ByteSource *source, uint32_t size, uint32_t offset, void *buffer,
                       uint32_t length)
{
    if (offset > size || length > size - offset) {
        return false;
    }
    return length == 0 || source->read(source->context, offset, buffer, length);
}

static bool same_text(const char *text, uint32_t length, const char *wanted)
{
    uint32_t index = 0;
    for (; index < length && wanted[index] != '\0'; index++) {
        if (text[index] != wanted[index]) {
            return false;
        }
    }
    return index == length && wanted[index] == '\0';
}

static bool same_text_folded(const char *text, uint32_t length, const char *wanted)
{
    uint32_t index = 0;
    for (; index < length && wanted[index] != '\0'; index++) {
        char character = text[index];
        char lowered =
            character >= 'A' && character <= 'Z' ? (char)(character - 'A' + 'a') : character;
        if (lowered != wanted[index]) {
            return false;
        }
    }
    return index == length && wanted[index] == '\0';
}

// Lyrics keys in Vorbis comments and MP4 free-form atoms.
static bool is_lyrics_key(const char *key, uint32_t length)
{
    return same_text_folded(key, length, "lyrics") ||
           same_text_folded(key, length, "unsyncedlyrics") ||
           same_text_folded(key, length, "syncedlyrics");
}

// Copies a value from the file to the sink, in chunks, up to EMBEDDED_LYRICS_LIMIT.
static void deliver_value(const ByteSource *source, uint32_t size, uint32_t offset,
                          uint32_t length, LyricsSink *out)
{
    uint8_t value[ID3_VALUE_CHUNK];
    if (length > EMBEDDED_LYRICS_LIMIT) {
        length = EMBEDDED_LYRICS_LIMIT;
    }
    for (uint32_t done = 0; done < length;) {
        uint32_t wanted = length - done < sizeof value ? length - done : (uint32_t)sizeof value;
        if (!read_bytes(source, size, offset + done, value, wanted)) {
            return;
        }
        deliver(out, (const char *)value, wanted);
        done += wanted;
    }
}

// USLT body: encoding byte, 3-byte language, description (terminated), text.
static void read_uslt(const ByteSource *source, uint32_t size, uint32_t offset, uint32_t length,
                      LyricsSink *out)
{
    static const uint8_t ZERO[2] = {0, 0};
    uint8_t encoding;
    if (length < 4 || !read_bytes(source, size, offset, &encoding, 1)) {
        return;
    }
    uint32_t width = encoding == 1 || encoding == 2 ? 2 : 1;
    uint32_t cursor = offset + 4;
    uint32_t end = offset + length;
    while (cursor + width <= end) {
        uint8_t pair[2];
        if (!read_bytes(source, size, cursor, pair, width)) {
            return;
        }
        bool terminator = width == 1 ? pair[0] == 0 : pair[0] == 0 && pair[1] == 0;
        if (terminator) {
            cursor += width;
            deliver_value(source, size, cursor, end - cursor, out);
            return;
        }
        cursor += width;
    }
    (void)ZERO;
}

// Scans an ID3v2 tag for USLT (or its 2.2 name ULT) frames.
static bool read_id3(const ByteSource *source, uint32_t size, uint32_t offset, LyricsSink *out)
{
    uint8_t header[ID3_HEADER];
    if (!read_bytes(source, size, offset, header, sizeof header) || header[0] != 'I' ||
        header[1] != 'D' || header[2] != '3') {
        return false;
    }
    uint8_t version = header[3];
    if (version < 2 || version > 4) {
        return false;
    }
    uint32_t tag_size = (uint32_t)(header[6] & 0x7F) << 21 | (uint32_t)(header[7] & 0x7F) << 14 |
                        (uint32_t)(header[8] & 0x7F) << 7 | (uint32_t)(header[9] & 0x7F);
    uint32_t end = offset + ID3_HEADER + tag_size;
    if (end < offset || end > size) {
        end = size;
    }
    uint32_t frame_header = version == 2 ? ID3_FRAME_HEADER_V2 : ID3_FRAME_HEADER;
    uint32_t cursor = offset + ID3_HEADER;
    uint8_t frame[ID3_FRAME_HEADER];
    while (cursor + frame_header <= end) {
        if (!read_bytes(source, size, cursor, frame, frame_header) || frame[0] == 0) {
            return out->any;
        }
        uint32_t length;
        if (version == 2) {
            length = (uint32_t)frame[3] << 16 | (uint32_t)frame[4] << 8 | frame[5];
        } else if (version == 4) {
            length = (uint32_t)(frame[4] & 0x7F) << 21 | (uint32_t)(frame[5] & 0x7F) << 14 |
                     (uint32_t)(frame[6] & 0x7F) << 7 | (uint32_t)(frame[7] & 0x7F);
        } else {
            length = be32(frame + 4);
        }
        uint32_t data = cursor + frame_header;
        if (data > end || length > end - data) {
            return out->any;
        }
        if ((version == 2 && same_text((const char *)frame, 3, "ULT")) ||
            (version != 2 && same_text((const char *)frame, 4, "USLT"))) {
            read_uslt(source, size, data, length, out);
        }
        cursor = data + length;
    }
    return out->any;
}

// Vorbis comment list: a length-prefixed vendor string, a count, then length-prefixed entries.
static void read_vorbis_comment(const ByteSource *source, uint32_t size, uint32_t body,
                                uint32_t end, LyricsSink *out)
{
    uint8_t word[4];
    if (!read_bytes(source, size, body, word, sizeof word)) {
        return;
    }
    uint32_t cursor = body + 4 + le32(word);
    if (cursor < body || cursor + 4 > end || !read_bytes(source, size, cursor, word, sizeof word)) {
        return;
    }
    uint32_t count = le32(word);
    cursor += 4;
    uint8_t key[VORBIS_KEY];
    for (uint32_t entry = 0; entry < count && cursor + 4 <= end; entry++) {
        if (!read_bytes(source, size, cursor, word, sizeof word)) {
            return;
        }
        uint32_t length = le32(word);
        cursor += 4;
        if (length > end - cursor) {
            return;
        }
        uint32_t prefix = length < sizeof key ? length : (uint32_t)sizeof key;
        if (!read_bytes(source, size, cursor, key, prefix)) {
            return;
        }
        uint32_t name = 0;
        while (name < prefix && key[name] != '=') {
            name++;
        }
        if (name < prefix && is_lyrics_key((const char *)key, name)) {
            deliver_value(source, size, cursor + name + 1, length - name - 1, out);
        }
        cursor += length;
    }
}

// FLAC metadata blocks: block type 4 is the Vorbis comment.
static bool read_flac(const ByteSource *source, uint32_t size, uint32_t offset, LyricsSink *out)
{
    uint8_t block[4];
    if (!read_bytes(source, size, offset, block, sizeof block) || block[0] != 'f' ||
        block[1] != 'L' || block[2] != 'a' || block[3] != 'C') {
        return false;
    }
    uint32_t cursor = offset + 4;
    while (cursor + 4 <= size) {
        if (!read_bytes(source, size, cursor, block, 4)) {
            return out->any;
        }
        bool last = (block[0] & 0x80) != 0;
        uint32_t length = (uint32_t)block[1] << 16 | (uint32_t)block[2] << 8 | block[3];
        uint32_t data = cursor + 4;
        if (data > size || length > size - data) {
            return out->any;
        }
        if ((block[0] & 0x7F) == 4) {
            read_vorbis_comment(source, size, data, data + length, out);
        }
        if (last) {
            break;
        }
        cursor = data + length;
    }
    return out->any;
}

static bool is_comment_header(const ByteSource *source, uint32_t size, uint32_t body,
                              uint32_t end)
{
    uint8_t head[8];
    if (end - body < 7 || !read_bytes(source, size, body, head, 7)) {
        return false;
    }
    if (head[0] == 3 && same_text((const char *)head + 1, 6, "vorbis")) {
        return true;
    }
    return head[0] == 8 && same_text((const char *)head + 1, 4, "Opus");
}

// Ogg: the second packet of the logical stream is the Vorbis/Opus comment header. Packets are
// split by the page lacing values; a comment header can span pages and usually fits the first.
static bool read_ogg(const ByteSource *source, uint32_t size, uint32_t offset, LyricsSink *out)
{
    uint8_t header[OGG_HEADER];
    uint32_t cursor = offset;
    uint32_t packet = 0;
    uint32_t packet_start = 0;
    bool continuing = false;
    for (uint32_t pages = 0; pages < LYRICS_SEARCH_PAGES && cursor + sizeof header <= size;
         pages++) {
        if (!read_bytes(source, size, cursor, header, sizeof header) || header[0] != 'O' ||
            header[1] != 'g' || header[2] != 'g' || header[3] != 'S') {
            return out->any;
        }
        uint32_t segments = header[26];
        uint8_t lacing[255];
        uint32_t body = cursor + (uint32_t)sizeof header + segments;
        if (body > size ||
            !read_bytes(source, size, cursor + (uint32_t)sizeof header, lacing, segments)) {
            return out->any;
        }
        uint32_t length = 0;
        for (uint32_t index = 0; index < segments; index++) {
            length += lacing[index];
        }
        if (length > size - body) {
            return out->any;
        }
        if (!continuing) {
            packet_start = body;
        }
        if (packet == 1) {
            uint32_t spans = length;
            for (uint32_t index = 0; index < segments; index++) {
                if (lacing[index] < 255) {
                    spans = packet_start - body;
                    for (uint32_t at = 0; at <= index; at++) {
                        spans += lacing[at];
                    }
                    break;
                }
            }
            bool complete = spans < length || (segments > 0 && lacing[segments - 1] < 255);
            if (complete && is_comment_header(source, size, packet_start, packet_start + spans)) {
                read_vorbis_comment(source, size, packet_start + 4, body + spans, out);
                return true;
            }
            if (!complete) {
                // The comment header spans pages; not supported by the simple walker.
                return out->any;
            }
            continuing = false;
        }
        // Skip the identification packet's bytes; whatever ends a packet increments the index.
        for (uint32_t index = 0; index < segments; index++) {
            if (lacing[index] < 255) {
                packet++;
                continuing = false;
            } else {
                continuing = true;
            }
        }
        cursor = body + length;
    }
    return out->any;
}

typedef struct Mp4Atom {
    uint32_t body;
    uint32_t end;
    char type[4];
} Mp4Atom;

static bool mp4_atom(const ByteSource *source, uint32_t size, uint32_t offset, uint32_t limit,
                     Mp4Atom *atom)
{
    uint8_t header[16];
    if (offset > limit || limit - offset < MP4_ATOM_HEADER ||
        !read_bytes(source, size, offset, header, MP4_ATOM_HEADER)) {
        return false;
    }
    uint64_t length = be32(header);
    uint32_t body = offset + MP4_ATOM_HEADER;
    if (length == 1) {
        if (limit - offset < 16 || !read_bytes(source, size, offset + 8, header + 8, 8)) {
            return false;
        }
        length = (uint64_t)be32(header + 8) << 32 | be32(header + 12);
        body = offset + 16;
    } else if (length == 0) {
        length = limit - offset;
    }
    if (length < body - offset || length > limit - offset) {
        return false;
    }
    atom->body = body;
    atom->end = offset + (uint32_t)length;
    for (int index = 0; index < 4; index++) {
        atom->type[index] = (char)header[4 + index];
    }
    return true;
}

static bool mp4_child(const ByteSource *source, uint32_t size, uint32_t start, uint32_t limit,
                      const char *type, Mp4Atom *found)
{
    uint32_t cursor = start;
    Mp4Atom atom;
    while (mp4_atom(source, size, cursor, limit, &atom)) {
        if (same_text(atom.type, 4, type)) {
            *found = atom;
            return true;
        }
        cursor = atom.end;
    }
    return false;
}

// ilst children: "\xa9lyr" holds the lyrics text; "----" may also hold a "lyrics" key.
static void mp4_ilst(const ByteSource *source, uint32_t size, uint32_t start, uint32_t end,
                     LyricsSink *out)
{
    uint32_t cursor = start;
    Mp4Atom item;
    while (mp4_atom(source, size, cursor, end, &item)) {
        if ((item.type[0] == '\xa9' && same_text(item.type + 1, 3, "lyr")) ||
            same_text(item.type, 4, "----")) {
            uint32_t child = item.body;
            Mp4Atom atom;
            char name[64];
            uint32_t name_length = 0;
            while (mp4_atom(source, size, child, item.end, &atom)) {
                if (same_text(atom.type, 4, "name") && atom.end - atom.body > 4) {
                    uint32_t length = atom.end - atom.body - 4;
                    if (length > sizeof name) {
                        length = sizeof name;
                    }
                    if (read_bytes(source, size, atom.body + 4, name, length)) {
                        name_length = length;
                    }
                } else if (same_text(atom.type, 4, "data") &&
                           atom.end - atom.body > MP4_DATA_HEADER &&
                           (item.type[0] == '\xa9' ||
                            (name_length > 0 && is_lyrics_key(name, name_length)))) {
                    deliver_value(source, size, atom.body + MP4_DATA_HEADER,
                                  atom.end - atom.body - MP4_DATA_HEADER, out);
                }
                child = atom.end;
            }
        }
        cursor = item.end;
    }
}

static bool read_mp4(const ByteSource *source, uint32_t size, uint32_t offset, LyricsSink *out)
{
    uint32_t cursor = offset;
    Mp4Atom atom;
    while (mp4_atom(source, size, cursor, size, &atom)) {
        if (same_text(atom.type, 4, "moov")) {
            Mp4Atom udta;
            Mp4Atom meta;
            Mp4Atom ilst;
            if (mp4_child(source, size, atom.body, atom.end, "udta", &udta) &&
                mp4_child(source, size, udta.body, udta.end, "meta", &meta) &&
                mp4_child(source, size, meta.body + MP4_META_HEADER, meta.end, "ilst", &ilst)) {
                mp4_ilst(source, size, ilst.body, ilst.end, out);
            }
        }
        cursor = atom.end;
    }
    return out->any;
}

// Tag format from the file name's extension: the same table the library scanner uses, kept
// here so the app does not link the scan library (which only lives in the rescan overlay).
typedef struct FormatName {
    const char *extension;
    TagFormat format;
} FormatName;

static const FormatName FORMATS[] = {
    {"flac", TAG_FORMAT_FLAC}, {"ogg", TAG_FORMAT_OGG}, {"opus", TAG_FORMAT_OGG},
    {"mp3", TAG_FORMAT_MP3},   {"m4a", TAG_FORMAT_MP4}, {"m4b", TAG_FORMAT_MP4},
    {"wav", TAG_FORMAT_WAV},   {"wma", TAG_FORMAT_WMA}, {"ape", TAG_FORMAT_APE},
    {"dsf", TAG_FORMAT_DSF},   {"dff", TAG_FORMAT_DFF}, {"qoa", TAG_FORMAT_QOA},
};

static char lower_char(char character)
{
    return character >= 'A' && character <= 'Z' ? (char)(character - 'A' + 'a') : character;
}

TagFormat embedded_lyrics_format_for_name(const char *name)
{
    const char *dot = NULL;
    for (const char *cursor = name; *cursor != '\0'; cursor++) {
        dot = *cursor == '.' ? cursor : dot;
    }
    if (dot == NULL || dot == name) {
        return TAG_FORMAT_UNKNOWN;
    }
    for (size_t index = 0; index < sizeof FORMATS / sizeof FORMATS[0]; index++) {
        const char *wanted = FORMATS[index].extension;
        const char *text = dot + 1;
        for (; *wanted != '\0'; text++, wanted++) {
            if (lower_char(*text) != *wanted) {
                break;
            }
        }
        if (*wanted == '\0' && *text == '\0') {
            return FORMATS[index].format;
        }
    }
    return TAG_FORMAT_UNKNOWN;
}

bool embedded_lyrics_read(ByteSource source, uint32_t size, TagFormat format,
                          EmbeddedLyricsSink sink, void *context)
{
    LyricsSink out = {.sink = sink, .context = context, .any = false};
    switch (format) {
    case TAG_FORMAT_MP3:
        return read_id3(&source, size, 0, &out);
    case TAG_FORMAT_FLAC:
        return read_flac(&source, size, 0, &out);
    case TAG_FORMAT_OGG:
        return read_ogg(&source, size, 0, &out);
    case TAG_FORMAT_MP4:
        return read_mp4(&source, size, 0, &out);
    case TAG_FORMAT_WAV:
    case TAG_FORMAT_WMA:
    case TAG_FORMAT_APE:
    case TAG_FORMAT_DSF:
    case TAG_FORMAT_DFF:
    case TAG_FORMAT_QOA:
    case TAG_FORMAT_UNKNOWN:
        return false;
    }
    return false;
}
