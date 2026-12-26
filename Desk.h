#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __clang__
#define DESK_NONNULL _Nonnull
#else
#define DESK_NONNULL
#endif

enum DeskAction {
    DESK_LOAD, DESK_ADD, DESK_TOGGLE, DESK_REMOVE, DESK_NOTE, DESK_COUNT, DESK_ITEM,
    DESK_TODAY, DESK_VIEW, DESK_FOCUS, DESK_MOVE, DESK_UNDO,
    DESK_DAY_SHIFT, DESK_DAY_LABEL, DESK_REPORT, DESK_BACKUP, DESK_RESTORE,
    DESK_SUMMARY, DESK_NOTE_GET, DESK_CAN_UNDO, DESK_TODAY_LABEL, DESK_TITLE, DESK_EDIT, DESK_CLOSE
};
// UTF-8; '=' success, '!' error. Copy the response before the next call.
// ITEM returns done (+/-), focus (* or space), scope (0/1/2), then title.
// TODAY accepts local YYYY-MM-DD; VIEW index: 0 today, 1 week, 2 later, 3 history.
// DAY_SHIFT index: 0 previous, 1 today, 2 next (clamped to today).
const char * DESK_NONNULL desk(int32_t action, size_t index, const char * DESK_NONNULL value);
