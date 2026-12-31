#include "core/volume_path.h"

__attribute__((noinline)) static bool same_name(const char *name, size_t length, const char *volume,
                                                size_t volume_length)
{
    if (length != volume_length) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        if (name[index] != volume[index]) {
            return false;
        }
    }
    return true;
}

bool volume_is_internal_name(const char *name, size_t length)
{
    return same_name(name, length, VOLUME_INTERNAL_NAME, VOLUME_INTERNAL_NAME_LENGTH);
}

bool volume_is_card_name(const char *name, size_t length)
{
    return same_name(name, length, VOLUME_CARD_NAME, VOLUME_CARD_NAME_LENGTH);
}

__attribute__((noinline)) static const char *inside_path(const char *path, const char *volume,
                                                         size_t length)
{
    if (path[0] == '/') {
        path++;
    }
    size_t index = 0;
    while (index < length && path[index] == volume[index]) {
        index++;
    }
    if (index != length) {
        return NULL;
    }
    const char *rest = path + index;
    if (*rest == '\0') {
        return "/";
    }
    return *rest == '/' ? rest : NULL;
}

const char *volume_internal_path(const char *path)
{
    return path[0] == '/' ? inside_path(path, VOLUME_INTERNAL_NAME, VOLUME_INTERNAL_NAME_LENGTH)
                          : NULL;
}

const char *volume_card_path(const char *path)
{
    return path[0] == '/' ? inside_path(path, VOLUME_CARD_NAME, VOLUME_CARD_NAME_LENGTH) : NULL;
}

const char *volume_strip_path(const char *path)
{
    const char *inside = inside_path(path, VOLUME_INTERNAL_NAME, VOLUME_INTERNAL_NAME_LENGTH);
    if (inside == NULL) {
        inside = inside_path(path, VOLUME_CARD_NAME, VOLUME_CARD_NAME_LENGTH);
    }
    if (inside == NULL) {
        inside = path;
    }
    while (*inside == '/') {
        inside++;
    }
    return inside;
}
