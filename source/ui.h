// SPDX-License-Identifier: AGPL-3.0-or-later
// The screens. Each ui_*.c draws one, and adds its touch targets (ui_hit.h) as it draws them.
#pragma once

#include "app.h"
#include "gfx.h"

// The library's list (layout pixels).
#define UI_LIST_TOP 112
#define UI_LIST_H 544     // Down to the help line.
#define UI_CELL_H 208

// The canvas': the toolbar at a side, the strip at the top, the help line.
#define UI_TOOLBAR_W 76
#define UI_STRIP_H 44
#define UI_FOOTER_H 56

void uiDraw(App *app, uint64_t now_ns);
void uiDrawLibrary(App *app);
void uiDrawCanvas(App *app, uint64_t now_ns);
void uiDrawStrip(App *app);  // The canvas' top (ui_strip.c).
void uiMinusPlus(float cx, float cy, float half, bool plus, Color color);
// The mouse's pointer, over everything.
void uiDrawPointer(const App *app);
void uiDrawRowsPanel(App *app);
void uiDrawPick(App *app);
void uiDrawMenus(App *app);  // The + menu, the exit question, the confirmations.
