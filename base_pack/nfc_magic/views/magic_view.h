#pragma once

#include "magic_draw.h"

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

// Shows one MagicModel at a time and turns the keys it draws into events. Up and Down move through a
// list or a text without one, and Back is left to the navigation callback.

// All below 100, where the app's own events start. A picked list item is its id instead, so an id
// has to stay below these.
typedef enum {
    MagicViewEventLeft = 90,
    MagicViewEventOk,
    MagicViewEventRight,
    MagicViewEventHeld, // the bar of a hold is full
} MagicViewEvent;

typedef void (*MagicViewCallback)(void* context, uint32_t event);

typedef struct MagicView MagicView;

MagicView* magic_view_alloc(MagicViewCallback callback, void* context);

void magic_view_free(MagicView* instance);

View* magic_view_get_view(MagicView* instance);

/** Starts a new screen: the model comes back locked and empty but for these, so fill it in and call
 *  magic_view_commit without delay. info may be NULL. */
MagicModel*
    magic_view_open(MagicView* instance, MagicScreen screen, const char* title, const char* info);

/** The model of the screen that is shown, to change a number on it. Ends with magic_view_commit. */
MagicModel* magic_view_lock(MagicView* instance);

/** The screen that is shown, or that was shown last. */
MagicScreen magic_view_get_screen(MagicView* instance);

/** The lines of a MagicScreenText, for between open and commit. */
FuriString* magic_view_get_text(MagicView* instance);

void magic_view_commit(MagicView* instance);

#ifdef __cplusplus
}
#endif
