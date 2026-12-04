// Touch targets. The UI adds a region for each control as it draws it; a
// tap is matched against the regions of the last frame, topmost first, so
// touch areas always match what is on screen.
#pragma once

#include <stdbool.h>

#define HIT_MAX_REGIONS 256

typedef enum {
    HIT_MENU_BUTTON,   // The three lines and the title: the + menu.
    HIT_TAB,           // arg: a library tab.
    HIT_LIST,          // The library's whole area, for drags.
    HIT_BOOK,          // arg: a cell of the library.
    HIT_BOOK_OPTIONS,  // arg: a cell: its three dots.
    HIT_SORT,
    HIT_BACK,          // The canvas' Back pill.
    HIT_CANVAS,        // Where it's drawn.
    HIT_TOOL,          // arg: a Tool.
    HIT_COLOR,         // arg: a color.
    HIT_WIDTH,         // arg: 0 thinner, 1 thicker.
    HIT_TOOLS,         // The three dots: the tools panel.
    HIT_UNDO,
    HIT_REDO,
    HIT_PAGE,          // arg: -1 the page before, 1 the next.
    HIT_ZOOM,          // arg: -1 out, 0 fit, 1 in.
    HIT_MENU_ITEM,     // arg: a row of the + menu (-1: the panel itself).
    HIT_EXIT_ITEM,     // arg: 0 Exit, 1 Cancel.
    HIT_CONFIRM_ITEM,  // arg: 0 the action, 1 Cancel.
    HIT_OVERLAY_OUT,   // Outside a panel: closes it.
    HIT_NOTICE,        // A notice bubble: a tap sends it away.
    HIT_ROW,           // arg: a row of a panel in pages (-1: the panel itself).
    HIT_ROW_STEP,      // arg: row * 2, + 1 from the middle of the value to the right: steps it back or forward.
    HIT_PANEL_BACK,    // A panel page's Back.
    HIT_PICK,          // arg: a row of a list to choose from.
    HIT_GUIDES,        // The toolbar's guides button: hides or shows them.
    HIT_EXPORT,        // The strip's Export: the + menu's Export group.
    HIT_LAYER,         // arg: the strip's layer chip (LAYER_HIT_*).
    HIT_PAGE_NEW,      // The strip's new page: after this one.
} HitKind;

enum { LAYER_HIT_PANEL, LAYER_HIT_UP, LAYER_HIT_DOWN, LAYER_HIT_SHOWN, LAYER_HIT_NEW };

typedef struct {
    int x, y, w, h;
    HitKind kind;
    int arg;
} HitRegion;

void uiHitReset(void);
void uiHitAdd(int x, int y, int w, int h, HitKind kind, int arg);
// Targets added from now on are cut to between top and bottom (a list's place).
void uiHitClip(int top, int bottom);
// The topmost region at (x, y), or NULL.
const HitRegion *uiHitFind(int x, int y);
// The regions of the last frame, bottom first: for checks.
int uiHitCount(void);
const HitRegion *uiHitAt(int index);
