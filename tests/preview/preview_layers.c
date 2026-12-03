// SPDX-License-Identifier: AGPL-3.0-or-later
// The preview's scenes of layers and brushes, each control by touch and by button.
#include <string.h>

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

void layerScenes(void)
{
    layersByTouch();
    layersByButtons();
}
