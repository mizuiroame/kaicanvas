// SPDX-License-Identifier: AGPL-3.0-or-later
// The preview's scenes of what came with 1.0: texts on the page (and, as they come, shapes, colors, the
// eraser that cuts, the lasso), each control by button and by touch.
#include <math.h>
#include <string.h>

#include "buttons.h"
#include "previewkit.h"

// A finger down and up at x, y: a tap on the page.
static void fingerTap(float x, float y)
{
    touchAt(1, x, y, 0, 0);
    g_now += 60000000;
    liftFinger();
}

static int textsNow(void)
{
    const Page *p = &g_app.canvas.page;
    int n = 0;
    for (int i = 0; i < p->item_count; i++)
        n += pageShows(&p->items[i]) && p->items[i].kind == INK_TEXT;
    return n;
}

static const InkItem *lastText(void)
{
    const Page *p = &g_app.canvas.page;
    for (int i = p->item_count - 1; i >= 0; i--)
        if (pageShows(&p->items[i]) && p->items[i].kind == INK_TEXT)
            return &p->items[i];
    return NULL;
}

// Where a text's middle is on the screen, layout pixels.
static void middleOf(const InkItem *t, float *x, float *y)
{
    const Viewport *v = &g_app.canvas.view;
    *x = v->x + (float)(t->box.x0 + t->box.x1) / 2 * v->scale;
    *y = v->y + (float)(t->box.y0 + t->box.y1) / 2 * v->scale;
}

static void textByTouch(void)
{
    tap(HIT_TOOL, TOOL_TEXT);
    expect(g_app.prefs.tool == TOOL_TEXT, "the text tool's button");
    int texts = textsNow();
    g_preview_typed = "Ondas: λ = v / f\nPeriodo T = 1 / f";
    fingerTap(760, 150);
    expect(textsNow() == texts + 1 && g_app.canvas.text_id == lastText()->id, "a tap writes a text there");
    tap(HIT_COLOR, 1);
    expect(lastText()->color == toolColor(TOOL_TEXT, 1), "a color goes to the chosen text");
    tap(HIT_WIDTH, 1);
    expect(lastText()->width == toolWidth(TOOL_TEXT, g_app.prefs.text_size), "and a size");
    settle();
    shot("17a-canvas-text");
    float x, y;
    middleOf(lastText(), &x, &y);
    int32_t was = lastText()->points[0].y;
    fingerStroke(x, y, x, y + 120, 0);
    expect(lastText()->points[0].y > was, "dragging a text moves it");
    middleOf(lastText(), &x, &y);
    g_preview_typed = "Ondas: λ = v / f";
    fingerTap(x, y);
    expect(!strcmp(lastText()->text, "Ondas: λ = v / f"), "a tap on the chosen text edits it");
    fingerTap(1150, 640);
    expect(g_app.canvas.text_id == 0 && textsNow() == texts + 1, "a tap away lets it go");
}

static void textByButtons(void)
{
    const InkItem *t = lastText();
    float x, y;
    middleOf(t, &x, &y);
    g_app.canvas.cursor.x = x, g_app.canvas.cursor.y = y;
    press(HidNpadButton_A);
    expect(g_app.canvas.text_id == lastText()->id, "A on a text chooses it");
    press(HidNpadButton_Right);
    expect(lastText()->color == toolColor(TOOL_TEXT, g_app.prefs.text_color), "the d-pad's color goes to it");
    press(HidNpadButton_Minus);
    expect(g_app.panel == PANEL_TOOLS, "- opens the tools");
    shot("17b-canvas-text-tools");
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows), edit = -1, del = -1;
    for (int i = 0; i < n; i++) {
        edit = !strcmp(rows[i].label, "Edit the chosen text") ? i : edit;
        del = !strcmp(rows[i].label, "Delete the chosen text") ? i : del;
    }
    expect(edit >= 0 && del >= 0, "the tools offer to edit and delete the chosen text");
    g_app.rows_cursor = edit;
    g_preview_typed = "Ondas: λ = v / f (m/s)";
    press(HidNpadButton_A);
    expect(!strcmp(lastText()->text, "Ondas: λ = v / f (m/s)") && g_app.panel == PANEL_NONE, "A on Edit");
    int texts = textsNow();
    tap(HIT_TOOLS, 0);
    tap(HIT_ROW, del);
    expect(textsNow() == texts - 1, "Delete, by touch");
    press(HidNpadButton_Y);
    expect(textsNow() == texts, "and Y brings it back");
    g_app.canvas.cursor.x = 900, g_app.canvas.cursor.y = 560;
    g_preview_typed = "Con el stick";
    press(HidNpadButton_ZR);
    expect(textsNow() == texts + 1, "ZR where there's no text writes one");
    settle();
    tap(HIT_TOOL, TOOL_PEN);
}

void v1Scenes(void)
{
    textByTouch();
    textByButtons();
}
