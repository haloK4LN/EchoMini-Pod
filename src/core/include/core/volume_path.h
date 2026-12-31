#pragma once

#include <stdbool.h>
#include <stddef.h>

#define VOLUME_INTERNAL_NAME ":internal"
#define VOLUME_CARD_NAME ":tf"

enum {
    VOLUME_INTERNAL_NAME_LENGTH = sizeof VOLUME_INTERNAL_NAME - 1,
    VOLUME_CARD_NAME_LENGTH = sizeof VOLUME_CARD_NAME - 1
};

bool volume_is_internal_name(const char *name, size_t length);
bool volume_is_card_name(const char *name, size_t length);
const char *volume_internal_path(const char *path);
const char *volume_card_path(const char *path);
const char *volume_strip_path(const char *path);
