// SPDX-License-Identifier: AGPL-3.0-or-later
// The preview's scenes of the tools that came with 1.0 after texts: shapes, the eraser that cuts and the
// lasso, each by button and by touch.
#include <string.h>

#include "buttons.h"
#include "previewkit.h"
#include "shape.h"
#include "symmetry.h"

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

// B closes a panel; on the canvas it would leave it.
// B until it's closed: a page opened from the + menu goes back to it first.
static void closePanel(void)
{
    for (int i = 0; i < 4 && g_app.panel != PANEL_NONE; i++)
        press(HidNpadButton_B);
    expect(g_app.panel == PANEL_NONE && g_app.view == VIEW_CANVAS, "back on the page");
}

static float screenX(int32_t x)
{
    return g_app.canvas.view.x + (float)x * g_app.canvas.view.scale;
}

static float screenY(int32_t y)
{
    return g_app.canvas.view.y + (float)y * g_app.canvas.view.scale;
}

static void shapesByTouch(void)
{
    tap(HIT_TOOL, TOOL_SHAPE);
    expect(g_app.prefs.tool == TOOL_SHAPE, "the shapes' button");
    tap(HIT_TOOLS, 0);
    int row = panelRow("Shape");
    expect(row >= 0, "the tools have a Shape row");
    int was = g_app.prefs.shape;
    tap(HIT_ROW_STEP, row * 2 + 1);
    expect(g_app.prefs.shape == (was + 1) % SHAPE_COUNT, "a tap on its right half changes the shape");
    g_app.prefs.shape = SHAPE_RECTANGLE;
    shot("18a-canvas-shape-tools");
    closePanel();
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
    int row = panelRow("Shape");
    g_app.rows_cursor = row;
    int was = g_app.prefs.shape;
    press(HidNpadButton_Right);
    expect(g_app.prefs.shape == (was + 1) % SHAPE_COUNT, "right on Shape changes it");
    g_app.prefs.shape = SHAPE_LINE;
    closePanel();
    int before = shownNow();
    g_app.canvas.cursor.x = 1150, g_app.canvas.cursor.y = 620;
    padHold(0, 0, 0, 0, 2);
    padHold(HidNpadButton_ZR, HidNpadButton_ZR, -24000, 0, 30);
    expect(g_app.canvas.stroke == STROKE_INK, "ZR drags a shape");
    padHold(0, 0, 0, 0, 2);
    expect(shownNow() == before + 1 && lastItem()->count == 2, "a line, by the stick");
    settle();
    tap(HIT_TOOL, TOOL_PEN);
}

static void colorsByTouchAndButtons(void)
{
    tap(HIT_TOOL, TOOL_PEN);
    int pen = g_app.prefs.pen_color;
    if (pen == 2)
        tap(HIT_COLOR, 3);
    tap(HIT_COLOR, 2);
    expect(g_app.prefs.pen_color == 2 && g_app.panel == PANEL_NONE, "a tap on a swatch chooses it");
    tap(HIT_COLOR, 2);
    int hue = panelRow("Hue");
    expect(g_app.panel == PANEL_TOOLS && hue >= 0 && g_app.rows_cursor == hue, "again: its hue, in the tools");
    uint32_t red = toolColor(TOOL_PEN, 2);
    tap(HIT_ROW_STEP, hue * 2 + 1);
    tap(HIT_ROW_STEP, hue * 2 + 1);
    expect(toolColor(TOOL_PEN, 2) != red && toolIsCustom(TOOL_PEN, 2), "its right half turns the hue");
    int bright = panelRow("Brightness");
    g_app.rows_cursor = bright;
    uint32_t was = toolColor(TOOL_PEN, 2);
    press(HidNpadButton_Left);
    expect(toolColor(TOOL_PEN, 2) != was, "left on Brightness darkens it");
    shot("21a-canvas-color");
    closePanel();
    int before = shownNow();
    fingerStroke(260, 600, 560, 620, 0);
    expect(shownNow() == before + 1 && lastItem()->color == toolColor(TOOL_PEN, 2), "drawn in it");
    tap(HIT_COLOR, 2);
    int original = panelRow("Original color");
    expect(original >= 0, "a changed color offers its original");
    tap(HIT_ROW, original);
    expect(toolColor(TOOL_PEN, 2) == 0xD92D2D && !toolIsCustom(TOOL_PEN, 2), "and gives it back");
    expect(lastItem() && lastItem()->color != 0xD92D2D, "what was drawn keeps its color");
    closePanel();
    g_app.prefs.pen_color = pen;
}

static void paperByMenu(void)
{
    for (int by_touch = 1; by_touch >= 0; by_touch--) {
        menuPick(MENU_GROUP_PAGE, MENU_PAGE_PAPER, by_touch);
        int row = panelRow("Paper");
        expect(g_app.panel == PANEL_TOOLS && g_app.tools_paper && row >= 0 && g_app.rows_cursor == row,
               "the page menu's paper: its page, on it");
        Paper was = g_app.canvas.page.paper;
        if (by_touch)
            tap(HIT_ROW_STEP, row * 2 + 1);
        else
            press(HidNpadButton_Right);
        expect(g_app.canvas.page.paper == (Paper)((was + 1) % PAPER_COUNT), "the next paper");
        if (by_touch)
            tap(HIT_ROW_STEP, row * 2);
        else
            press(HidNpadButton_Left);
        expect(g_app.canvas.page.paper == was, "and back");
        closePanel();
    }
}

static void guidesByTouchAndButtons(void)
{
    bool was = g_app.prefs.guides_hidden;
    tap(HIT_GUIDES, 0);
    expect(g_app.prefs.guides_hidden != was && g_app.canvas.page.guides_hidden != was, "the guides button");
    settle();
    shot("22a-canvas-no-guides");
    tap(HIT_GUIDES, 0);
    expect(g_app.prefs.guides_hidden == was, "and again");
    menuPick(MENU_GROUP_VIEW, MENU_GUIDES, false);
    expect(g_app.prefs.guides_hidden != was, "+ > View > A on it");
    menuPick(MENU_GROUP_VIEW, MENU_GUIDES, true);
    expect(g_app.prefs.guides_hidden == was && g_app.panel == PANEL_NONE, "a tap on it");
    closePanel();
}

static void cutByTouchAndButtons(void)
{
    tap(HIT_TOOL, TOOL_ERASER);
    g_app.prefs.eraser_cuts = false;
    tap(HIT_TOOLS, 0);
    int row = panelRow("Erases");
    expect(row >= 0, "the eraser's tools have Erases");
    tap(HIT_ROW_STEP, row * 2 + 1);
    expect(g_app.prefs.eraser_cuts, "a tap: only where it goes");
    shot("19a-canvas-eraser-cuts");
    closePanel();
    tap(HIT_TOOL, TOOL_PEN);
    tap(HIT_TOOL, TOOL_ERASER);
    expect(g_app.prefs.eraser_cuts, "it stays so");
    press(HidNpadButton_Minus);
    g_app.rows_cursor = row;
    press(HidNpadButton_Right);
    expect(!g_app.prefs.eraser_cuts, "right on it: whole strokes again");
    press(HidNpadButton_Right);
    closePanel();
    const InkItem *r = NULL;
    const Page *p = &g_app.canvas.page;
    for (int i = 0; i < p->item_count; i++)
        r = !r && pageShows(&p->items[i]) && p->items[i].count == 5 ? &p->items[i] : r;  // The rectangle, first.
    int before = shownNow();
    int64_t rect = r->id;
    float x = screenX((r->box.x0 + r->box.x1) / 2), y0 = screenY(r->box.y0) - 30, y1 = screenY(r->box.y1) + 30;
    fingerStroke(x, y0, x, y1, 0);
    // The rectangle and what else the line crosses (waves, the arrow): each in two, the rectangle replaced.
    expect(shownNow() > before + 1 && !pageShows(pageFind(&g_app.canvas.page, rect)), "the rectangle cut in two");
    settle();
    shot("19b-canvas-cut");
    press(HidNpadButton_Y);
    expect(shownNow() == before, "Y puts it back whole");
    g_app.prefs.eraser_cuts = false;
    tap(HIT_TOOL, TOOL_PEN);
}

// The page's paper to pixels (by touch), the pen filling cells by touch and by the stick, then all as it was.
static void pixelsByTouchAndButtons(void)
{
    Paper was = g_app.canvas.page.paper;
    tap(HIT_TOOL, TOOL_PEN);
    menuPick(MENU_GROUP_PAGE, MENU_PAGE_PAPER, true);
    for (int i = 0; i < PAPER_COUNT && g_app.canvas.page.paper != PAPER_PIXEL16; i++)
        tap(HIT_ROW_STEP, panelRow("Paper") * 2 + 1);
    expect(g_app.canvas.page.paper == PAPER_PIXEL16, "the page's paper: pixels, 16 across");
    expect(panelRow("Cells") >= 0 && panelRow("Cell size") < 0, "how many cells; no size: they're by number");
    closePanel();
    tap(HIT_TOOLS, 0);
    expect(panelRow("Brush") < 0, "no Brush row on pixels: the pen fills cells");
    closePanel();
    int before = shownNow();
    fingerStroke(700, 300, 1000, 330, 0);
    expect(shownNow() == before + 1 && lastItem()->kind == INK_PIXELS && lastItem()->count >= 3, "a finger fills cells");
    g_app.canvas.cursor.x = 900, g_app.canvas.cursor.y = 600;
    padHold(0, 0, 0, 0, 2);
    padHold(HidNpadButton_ZR, HidNpadButton_ZR, 24000, 0, 30);
    padHold(0, 0, 0, 0, 2);
    expect(shownNow() == before + 2 && lastItem()->kind == INK_PIXELS, "and so does the stick");
    settle();
    shot("23a-canvas-pixels");
    press(HidNpadButton_Y);
    press(HidNpadButton_Y);
    expect(shownNow() == before, "Y takes them back");
    menuPick(MENU_GROUP_PAGE, MENU_PAGE_PAPER, false);
    g_app.rows_cursor = panelRow("Paper");
    for (int i = 0; i < PAPER_COUNT && g_app.canvas.page.paper != was; i++)
        press(HidNpadButton_Left);
    expect(g_app.canvas.page.paper == was, "left on it, back to the paper it had");
    expect(g_app.rows_cursor == panelRow("Paper"), "the cursor stays on it as the Cells row goes");
    closePanel();
    press(HidNpadButton_Minus);
    expect(panelRow("Brush") >= 0, "the Brush row is back");
    closePanel();
}

// Symmetry from the + menu by touch, a stroke and its mirror as one undo, then by buttons from the tools panel.
static void symmetryByTouchAndButtons(void)
{
    tap(HIT_TOOL, TOOL_PEN);
    menuPick(MENU_GROUP_VIEW, MENU_SYMMETRY, true);
    expect(g_app.panel == PANEL_TOOLS && g_app.tools_symmetry, "+ > View > Symmetry: its page of the tools");
    tap(HIT_ROW_STEP, 1);
    expect(g_app.prefs.symmetry == SYMMETRY_VERTICAL, "a tap: vertical");
    tap(HIT_ROW_STEP, panelRow("Vertical axis") * 2 + 1);
    tap(HIT_ROW_STEP, panelRow("Vertical axis") * 2);
    shot("24a-symmetry-panel");
    closePanel();
    int before = shownNow();
    fingerStroke(700, 300, 800, 420, 0);
    expect(shownNow() == before + 2, "a stroke and its mirror");
    settle();
    shot("24b-canvas-symmetry");
    press(HidNpadButton_Y);
    expect(shownNow() == before, "one Y takes both back");
    press(HidNpadButton_Minus);
    g_app.rows_cursor = panelRow("Symmetry");
    press(HidNpadButton_A);
    expect(g_app.tools_symmetry && g_app.rows_cursor == 0, "A on Symmetry: its page");
    press(HidNpadButton_Right);
    expect(g_app.prefs.symmetry == SYMMETRY_HORIZONTAL, "right: horizontal");
    press(HidNpadButton_Right);
    press(HidNpadButton_Right);
    expect(g_app.prefs.symmetry == SYMMETRY_OFF, "and round to off");
    closePanel();
}

// The lasso: drawn around by a finger, moved and scaled by touch; everything chosen, nudged, dragged by the
// stick and deleted by buttons; each change one Y.
static void lassoLoop(float x0, float y0, float x1, float y1)
{
    const float corners[5][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0 + 2}};
    for (int k = 0; k < 4; k++)
        for (int i = 0; i <= 15; i++) {
            float t = (float)i / 15;
            touchAt(1, corners[k][0] + (corners[k + 1][0] - corners[k][0]) * t,
                    corners[k][1] + (corners[k + 1][1] - corners[k][1]) * t, 0, 0);
        }
    liftFinger();
}

static void lassoByTouch(void)
{
    tap(HIT_TOOL, TOOL_LASSO);
    expect(g_app.prefs.tool == TOOL_LASSO, "the lasso's button");
    lassoLoop(560, 200, 1240, 580);
    int chosen = lassoChosen(&g_app);
    expect(chosen > 0, "a loop by a finger chooses what it goes around");
    settle();
    shot("27a-canvas-lasso");
    InkBox was = lassoBox(&g_app);
    int ops = g_app.canvas.page.op_position;
    float cx = screenX((was.x0 + was.x1) / 2), cy = screenY((was.y0 + was.y1) / 2);
    fingerStroke(cx, cy, cx + 80, cy + 40, 0);
    InkBox moved = lassoBox(&g_app);
    expect(moved.x0 > was.x0 && moved.y0 > was.y0 && lassoChosen(&g_app) == chosen && g_app.canvas.page.op_position == ops + 1,
           "dragged from inside: moved, as one step");
    if (lassoCanScale(&g_app)) {
        float hx = screenX(moved.x1), hy = screenY(moved.y1);
        fingerStroke(hx, hy, hx + 60, hy + 60, 0);
        expect(lassoBox(&g_app).x1 - lassoBox(&g_app).x0 > moved.x1 - moved.x0, "the corner's handle makes it bigger");
        settle();
        shot("27b-canvas-lasso-scaled");
        press(HidNpadButton_Y);
    }
    press(HidNpadButton_Y);
    expect(g_app.canvas.page.op_position == ops && lassoChosen(&g_app) == 0, "Y takes the move back");
    tap(HIT_TOOLS, 0);
    int all = panelRow("Choose everything on this layer");
    expect(all >= 0 && panelRow("Width") < 0 && panelRow("Color") < 0, "the lasso's tools: everything, no width or color");
    tap(HIT_ROW, all);
    chosen = lassoChosen(&g_app);
    expect(g_app.panel == PANEL_NONE && chosen > 0, "a tap on it chooses everything on the layer");
    tap(HIT_TOOLS, 0);
    int del = panelRow("Delete what's chosen");
    expect(del >= 0, "with something chosen, the tools can delete it");
    shot("27c-lasso-tools");
    int before = shownNow();
    tap(HIT_ROW, del);
    expect(shownNow() == before - chosen && g_app.panel == PANEL_NONE, "a tap on it deletes what's chosen");
    press(HidNpadButton_Y);
    expect(shownNow() == before, "Y puts it back");
}

static void lassoByButtons(void)
{
    press(HidNpadButton_Minus);
    g_app.rows_cursor = panelRow("Choose everything on this layer");
    press(HidNpadButton_A);
    int chosen = lassoChosen(&g_app);
    expect(g_app.panel == PANEL_NONE && chosen > 0, "A on it chooses everything");
    InkBox was = lassoBox(&g_app);
    press(HidNpadButton_Right);
    press(HidNpadButton_Down);
    expect(lassoBox(&g_app).x0 > was.x0 && lassoBox(&g_app).y0 > was.y0, "the d-pad moves what's chosen");
    InkBox moved = lassoBox(&g_app);
    g_app.canvas.cursor.x = screenX((moved.x0 + moved.x1) / 2), g_app.canvas.cursor.y = screenY((moved.y0 + moved.y1) / 2);
    padHold(0, 0, 0, 0, 2);
    padHold(HidNpadButton_ZR, HidNpadButton_ZR, -20000, 0, 20);
    padHold(0, 0, 0, 0, 2);
    expect(lassoBox(&g_app).x0 < moved.x0, "ZR and the stick drag it");
    press(HidNpadButton_Y);
    press(HidNpadButton_Y);
    press(HidNpadButton_Y);
    press(HidNpadButton_Minus);
    g_app.rows_cursor = panelRow("Choose everything on this layer");
    press(HidNpadButton_A);
    int before = shownNow();
    press(HidNpadButton_Minus);
    g_app.rows_cursor = panelRow("Delete what's chosen");
    press(HidNpadButton_A);
    expect(shownNow() < before, "A on Delete what's chosen");
    press(HidNpadButton_Y);
    expect(shownNow() == before, "and Y");
    tap(HIT_TOOL, TOOL_PEN);
    expect(lassoChosen(&g_app) == 0, "another tool lets go of what's chosen");
}

void toolScenes(void)
{
    shapesByTouch();
    shapesByButtons();
    colorsByTouchAndButtons();
    paperByMenu();
    guidesByTouchAndButtons();
    cutByTouchAndButtons();
    pixelsByTouchAndButtons();
    symmetryByTouchAndButtons();
    lassoByTouch();
    lassoByButtons();
}
