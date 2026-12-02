// SPDX-License-Identifier: AGPL-3.0-or-later
// The preview's scenes of the tools that came with 1.0 after texts: shapes, the eraser that cuts and the
// lasso, each by button and by touch.
#include <string.h>

#include "buttons.h"
#include "previewkit.h"
#include "shape.h"

static void padHold(uint64_t pressed, uint64_t held, int lx, int ly, int frames)
{
    for (int i = 0; i < frames; i++) {
        PadInput pad = {.pressed = i == 0 ? pressed : 0, .held = held, .lx = lx, .ly = ly, .seconds = 1.0f / 60};
        frame(&pad);
    }
}

static const InkItem *lastItem(void)
{
    const Page *p = &g_app.canvas.page;
    for (int i = p->item_count - 1; i >= 0; i--)
        if (pageShows(&p->items[i]))
            return &p->items[i];
    return NULL;
}

// The row of the tools panel with this label, or -1.
static int rowOf(const char *label)
{
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows);
    for (int i = 0; i < n; i++)
        if (!strcmp(rows[i].label, label))
            return i;
    return -1;
}



static void shapesByTouch(void)
{
    tap(HIT_TOOL, TOOL_SHAPE);
    expect(g_app.prefs.tool == TOOL_SHAPE, "the shapes' button");
    tap(HIT_TOOLS, 0);
    int row = rowOf("Shape");
    expect(row >= 0, "the tools have a Shape row");
    int was = g_app.prefs.shape;
    tap(HIT_ROW_STEP, row * 2 + 1);
    expect(g_app.prefs.shape == (was + 1) % SHAPE_COUNT, "a tap on its right half changes the shape");
    g_app.prefs.shape = SHAPE_RECTANGLE;
    shot("18a-canvas-shape-tools");
    press(HidNpadButton_B);
    int before = shownNow();
    fingerStroke(700, 390, 880, 500, 0);
    const InkItem *r = lastItem();
    expect(shownNow() == before + 1 && r && r->kind == INK_PEN && r->count == 5, "a drag draws a rectangle");
    g_app.prefs.shape = SHAPE_ELLIPSE;
    fingerStroke(930, 390, 1100, 500, 0);
    g_app.prefs.shape = SHAPE_ARROW;
    fingerStroke(700, 540, 1000, 528, 0);
    expect(shownNow() == before + 3, "an ellipse and an arrow too");
    settle();
    shot("18b-canvas-shapes");
}

static void shapesByButtons(void)
{
    press(HidNpadButton_Minus);
    int row = rowOf("Shape");
    g_app.rows_cursor = row;
    int was = g_app.prefs.shape;
    press(HidNpadButton_Right);
    expect(g_app.prefs.shape == (was + 1) % SHAPE_COUNT, "right on Shape changes it");
    g_app.prefs.shape = SHAPE_LINE;
    press(HidNpadButton_B);
    int before = shownNow();
    g_app.canvas.cursor.x = 1120, g_app.canvas.cursor.y = 600;
    padHold(0, 0, 0, 0, 2);
    padHold(HidNpadButton_ZR, HidNpadButton_ZR, 0, -24000, 30);
    expect(g_app.canvas.stroke == STROKE_INK, "ZR drags a shape");
    padHold(0, 0, 0, 0, 2);
    expect(shownNow() == before + 1 && lastItem()->count == 2, "a line, by the stick");
    settle();
    tap(HIT_TOOL, TOOL_PEN);
}




void toolScenes(void)
{
    shapesByTouch();
    shapesByButtons();
}
