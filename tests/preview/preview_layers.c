// SPDX-License-Identifier: AGPL-3.0-or-later
// The preview's scenes of layers and brushes, each control by touch and by button.
#include <string.h>

#include "brush.h"
#include "buttons.h"
#include "previewkit.h"

static const Page *page(void)
{
    return &g_app.canvas.page;
}

static const InkItem *lastShown(void)
{
    const Page *p = page();
    for (int i = p->item_count - 1; i >= 0; i--)
        if (pageShows(&p->items[i]))
            return &p->items[i];
    return NULL;
}

static const Layer *active(void)
{
    return &page()->layers.at[pageActiveIndex(page())];
}

static void closePanel(void)
{
    if (g_app.panel != PANEL_NONE)
        press(HidNpadButton_B);
    expect(g_app.panel == PANEL_NONE && g_app.view == VIEW_CANVAS, "back on the page");
}

// From the + menu by touch: a new layer, its opacity, its name, which one is active; a stroke goes on it.
static void layersByTouch(void)
{
    tap(HIT_TOOL, TOOL_PEN);
    press(HidNpadButton_Plus);
    tap(HIT_MENU_ITEM, menuRowOf(MENU_LAYERS));
    expect(g_app.panel == PANEL_TOOLS && g_app.tools_layers, "the menu's Layers: its page of the tools");
    int count = page()->layers.count;
    tap(HIT_ROW, panelRow("New layer"));
    expect(page()->layers.count == count + 1 && pageActiveIndex(page()) == count, "New layer, by touch: on top");
    tap(HIT_ROW_STEP, panelRow("Opacity") * 2);
    expect(active()->opacity == 90, "a tap on the left of Opacity: 90 %");
    g_preview_typed = "Sombras";
    tap(HIT_ROW, panelRow("Name"));
    expect(!strcmp(active()->name, "Sombras"), "Name, with the keyboard");
    tap(HIT_ROW_STEP, panelRow("Layer") * 2);
    expect(pageActiveIndex(page()) == count - 1, "a tap on the left of Layer: the one under it");
    tap(HIT_ROW_STEP, panelRow("Layer") * 2 + 1);
    expect(pageActiveIndex(page()) == count, "and on the right: back up");
    shot("25a-layers-panel");
    closePanel();
    fingerStroke(760, 330, 1000, 460, 60);
    expect(lastShown() && lastShown()->layer == active()->id, "a stroke on the active layer");
    settle();
    shot("25b-canvas-layers");
}

// From the tools panel by buttons: hide it (nothing is drawn on it then), move it, delete it; Y takes each back.
static void layersByButtons(void)
{
    int shown = shownNow(), count = page()->layers.count;
    press(HidNpadButton_Minus);
    g_app.rows_cursor = panelRow("Layers");
    press(HidNpadButton_A);
    expect(g_app.tools_layers && g_app.rows_cursor == 0, "A on Layers: its page");
    g_app.rows_cursor = panelRow("Shown");
    press(HidNpadButton_Right);
    expect(active()->hidden, "right on Shown: hidden");
    closePanel();
    fingerStroke(760, 520, 1000, 560, 0);
    expect(shownNow() == shown, "nothing drawn on a hidden layer");
    shotWithNotices("25c-canvas-layer-hidden");
    press(HidNpadButton_Minus);
    g_app.rows_cursor = panelRow("Layers");
    press(HidNpadButton_A);
    g_app.rows_cursor = panelRow("Shown");
    press(HidNpadButton_Left);
    expect(!active()->hidden, "left on Shown: shown again");
    g_app.rows_cursor = panelRow("Move it down");
    press(HidNpadButton_A);
    expect(pageActiveIndex(page()) == count - 2, "Move it down");
    g_app.rows_cursor = panelRow("Delete this layer");
    press(HidNpadButton_A);
    expect(page()->layers.count == count - 1 && !pageDrawn(page(), lastShown()), "Delete this layer: its stroke goes");
    closePanel();
    press(HidNpadButton_Y);
    expect(page()->layers.count == count && shownNow() == shown, "Y brings it back");
    for (int i = 0; i < 7; i++)  // Moved, shown, hidden, the stroke, the name, the opacity, the layer.
        press(HidNpadButton_Y);
    expect(page()->layers.count == count - 1 && shownNow() == shown - 1, "and every change before it");
    settle();
}

// The pen's Brush row: opened and stepped by touch, then by buttons; each brush draws its kind, the nib a pen's.
static void brushes(void)
{
    tap(HIT_TOOL, TOOL_PEN);
    tap(HIT_TOOLS, 0);
    int row = panelRow("Brush");
    expect(row >= 0 && g_app.prefs.brush == BRUSH_PEN, "the pen's tools: a Brush row");
    tap(HIT_ROW_STEP, row * 2 + 1);
    expect(g_app.prefs.brush == BRUSH_PENCIL, "a tap on the right of Brush: Pencil");
    closePanel();
    fingerStroke(820, 150, 1080, 170, 20);
    settle();
    expect(lastShown() && lastShown()->kind == INK_PENCIL, "a pencil stroke");
    static const struct {
        Brush brush;
        InkKind kind;
        float y;
    } NEXT[] = {{BRUSH_MARKER, INK_MARKER, 200}, {BRUSH_SOFT, INK_SOFT, 250}, {BRUSH_CALLIGRAPHY, INK_PEN, 300}};
    for (size_t i = 0; i < sizeof(NEXT) / sizeof(NEXT[0]); i++) {
        press(HidNpadButton_Minus);
        g_app.rows_cursor = panelRow("Brush");
        press(HidNpadButton_Right);
        expect(g_app.prefs.brush == (int)NEXT[i].brush, "right on Brush: the next one");
        closePanel();
        fingerStroke(820, NEXT[i].y, 1080, NEXT[i].y + 20, 20);
        settle();
        expect(lastShown() && lastShown()->kind == NEXT[i].kind, "its stroke's kind");
    }
    const InkItem *nib = lastShown();
    int thin = 0xFFFF, wide = 0;
    for (int i = 0; nib && i < nib->count; i++) {
        thin = nib->points[i].r < thin ? nib->points[i].r : thin;
        wide = nib->points[i].r > wide ? nib->points[i].r : wide;
    }
    expect(nib && wide > thin, "the nib: wider across its edge");
    settle();
    shot("26a-canvas-brushes");
    press(HidNpadButton_Minus);
    g_app.rows_cursor = panelRow("Brush");
    press(HidNpadButton_Right);
    expect(g_app.prefs.brush == BRUSH_PEN, "and round to the pen");
    tap(HIT_ROW_STEP, panelRow("Brush") * 2);
    expect(g_app.prefs.brush == BRUSH_CALLIGRAPHY, "a tap on the left: back to the last");
    shot("26b-tools-brush");
    press(HidNpadButton_Right);
    closePanel();
}

void layerScenes(void)
{
    layersByTouch();
    layersByButtons();
    brushes();
}
