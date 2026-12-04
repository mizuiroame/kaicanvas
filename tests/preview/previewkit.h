// SPDX-License-Identifier: AGPL-3.0-or-later
// Pictures, targets, buttons, sticks and fingers for the preview (previewkit.c), shared by its scenes.
#pragma once

#include "app.h"
#include "gfx.h"
#include "ui.h"
#include "ui_hit.h"

#define FRAME_NS 16666667ull
#define STEP_NS 300000000ull
#define expect(ok, what) expectAt(__LINE__, ok, what)
#define tap(kind, arg) tapAt(__LINE__, kind, arg)

extern const char *g_preview_typed;
extern int g_problems, g_expected;
extern const char *g_dir;
extern uint64_t g_now;
extern App g_app;

void expectAt(int line, bool ok, const char *what);
void writePpm(const char *name);
void draw(void);
bool isBackground(const HitRegion *r);
void checkTouch(const char *name);
void shot(const char *name);
void shotWithNotices(const char *name);  // The notices on screen too.
void frame(const PadInput *pad);
void press(uint64_t buttons);
void touchAt(int count, float x1, float y1, float x2, float y2);
void liftFinger(void);
const HitRegion *targetOf(HitKind kind, int arg);
int panelRow(const char *label);
int menuRowOf(MenuItem item);  // preview.c: the open menu's row with it, or -1.
void menuPick(MenuItem group, MenuItem item, bool by_touch);  // + , the group, the item.  // The open panel's row with this label, or -1.
void tapAt(int line, HitKind kind, int arg);
void fingerStroke(float x0, float y0, float x1, float y1, float bend);
bool settledNow(void);
void settle(void);
int shownNow(void);
void newNotebook(const char *title);
void demoScenes(void);  // demo.c
void v1Scenes(void);    // preview_v1.c
void toolScenes(void);  // preview_tools.c
void layerScenes(void);  // preview_layers.c
void sizeScenes(void);   // preview_menus.c
void menuScenes(void);   // preview_menus.c
