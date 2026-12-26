#pragma once
#include <stdint.h>
#include <stddef.h>

#ifndef __clang__
#define DESK_NONNULL
#else
#define DESK_NONNULL _Nonnull
#endif

enum DeskAction {
    DESK_LOAD, DESK_ADD, DESK_TOGGLE, DESK_REMOVE, DESK_NOTE, DESK_COUNT, DESK_ITEM
};

// UTF-8. '=' indicates success, '!' an error. Copy before the next call.
const char * DESK_NONNULL desk(int32_t action, size_t index, const char * DESK_NONNULL value);
