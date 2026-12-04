// SPDX-License-Identifier: AGPL-3.0-or-later
// The preview's scenes of a page of one's own size: the New notebook panel's format, width, height, keeping
// the proportion, the paper and its cells, by touch and by buttons; the page it makes, and its paper's page.
#include <string.h>

#include "buttons.h"
#include "pagesize.h"
#include "previewkit.h"

static const char *valueOf(const char *label)
{
    static PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows), i = panelRow(label);
    return i >= 0 && i < n ? rows[i].value : "";
}

static void toFormat(const char *name)
{
    for (int i = 0; i < pageFormatCount() && strcmp(valueOf("Format"), name); i++)
        tap(HIT_ROW_STEP, panelRow("Format") * 2 + 1);
    expect(!strcmp(valueOf("Format"), name), "a format, by touch");
}

// A phone's page, made a bit narrower by touch and typed taller by buttons, keeping its proportion.
static void sizeByTouchAndButtons(void)
{
    press(HidNpadButton_Y);
    expect(g_app.panel == PANEL_NEW, "Y: New notebook");
    g_preview_typed = "Bocetos";
    tap(HIT_ROW, panelRow("Title"));
    toFormat("Phone 9:16");
    expect(!strcmp(valueOf("Page width"), "1080 px") && !strcmp(valueOf("Page height"), "1920 px"), "its size");
    shot("02a-new-format");
    tap(HIT_ROW_STEP, panelRow("Keep proportion") * 2 + 1);
    expect(g_app.prefs.new_keep, "keep the proportion, by touch");
    tap(HIT_ROW_STEP, panelRow("Page width") * 2);
    expect(!strcmp(valueOf("Page width"), "1070 px") && !strcmp(valueOf("Page height"), "1902 px"), "the width's left arrow");
    g_preview_typed = "720";
    tap(HIT_ROW, panelRow("Page width"));
    expect(!strcmp(valueOf("Page width"), "720 px") && !strcmp(valueOf("Page height"), "1280 px"), "a tap on Width types it");
    g_app.rows_cursor = panelRow("Page height");
    g_preview_typed = "1600";
    press(HidNpadButton_A);
    expect(!strcmp(valueOf("Page height"), "1600 px") && !strcmp(valueOf("Page width"), "900 px"), "A on Height types it");
    press(HidNpadButton_Right);
    expect(!strcmp(valueOf("Page height"), "1610 px"), "right on it: 10 more");
    press(HidNpadButton_Left);
    g_app.rows_cursor = panelRow("Keep proportion");
    press(HidNpadButton_Right);
    expect(!g_app.prefs.new_keep && !strcmp(valueOf("Format"), "Custom"), "by buttons too; a size of one's own");
}

// The paper by buttons to cells, their size stepped by touch and typed; then made, and its paper's page.
static void cellsByTouchAndButtons(void)
{
    g_app.rows_cursor = panelRow("Paper");
    for (int i = 0; i < PAPER_COUNT && g_app.prefs.new_paper != PAPER_PX12; i++)
        press(HidNpadButton_Right);
    expect(!strcmp(valueOf("Cell size"), "12 px") && !strcmp(valueOf("Cells"), "75 \xC3\x97 133"), "cells of 12 px");
    tap(HIT_ROW_STEP, panelRow("Cell size") * 2 + 1);
    expect(pixelCellPixels(g_app.prefs.new_paper) == 13, "its right arrow: 13");
    g_preview_typed = "18";
    tap(HIT_ROW, panelRow("Cell size"));
    expect(pixelCellPixels(g_app.prefs.new_paper) == 18, "a tap on it types it");
    g_app.rows_cursor = panelRow("Page width");
    press(HidNpadButton_Right);
    expect(!strcmp(valueOf("Page width"), "918 px"), "on cells, the width steps by a cell");
    shot("02b-new-custom");
    g_app.rows_cursor = panelRow("Create");
    press(HidNpadButton_A);
    settle();
    expect(canvasReady(&g_app) && g_app.canvas.page.w == pageUnits(918) && g_app.canvas.page.h == pageUnits(1600),
           "a page of that size");
    fingerStroke(600, 200, 700, 500, 30);
    settle();
    shot("10b-canvas-custom-size");
    menuPick(MENU_GROUP_PAGE, MENU_PAGE_PAPER, true);
    expect(!strcmp(valueOf("Page size"), "918 \xC3\x97 1600 px") && !strcmp(valueOf("Cell size"), "18 px"),
           "its paper's page: the size, the cells");
    g_app.rows_cursor = panelRow("Cell size");
    press(HidNpadButton_Left);
    expect(pixelCellPixels(g_app.canvas.page.paper) == 17, "left on the cell size: 17");
    shot("15c-paper-cells");
    press(HidNpadButton_Right);
    for (int i = 0; i < 4 && g_app.panel != PANEL_NONE; i++)
        press(HidNpadButton_B);
    press(HidNpadButton_B);
    settle();
    expect(g_app.view == VIEW_LIBRARY, "back in the library");
}

// The + menu on the canvas: each group opens its page and Back (by touch or B) returns to its row; + again asks
// to exit; the three lines open the menu.
void menuScenes(void)
{
    press(HidNpadButton_Plus);
    expect(g_app.panel == PANEL_MENU, "+ opens the menu");
    shot("20-menu-canvas");
    MenuItem rows[MENU_COUNT];
    int n = appMenuRows(&g_app, rows);
    for (int i = 0; i < n; i++) {
        if (!appMenuIsGroup(rows[i]))
            continue;
        tap(HIT_MENU_ITEM, i);
        expect(g_app.menu_page == rows[i], "a group opens its page");
        shot(rows[i] == MENU_GROUP_PAGE     ? "21-menu-page"
             : rows[i] == MENU_GROUP_EXPORT ? "21b-menu-export"
             : rows[i] == MENU_GROUP_VIEW   ? "21c-menu-view"
                                            : "22-menu-notebook");
        if (i % 2)
            tap(HIT_PANEL_BACK, -2);
        else
            press(HidNpadButton_B);
        expect(g_app.menu_page == MENU_TOP && g_app.menu_cursor == i, "and Back comes back to it");
    }
    press(HidNpadButton_Plus);
    expect(g_app.panel == PANEL_EXIT, "+ again asks to exit");
    shot("23-exit");
    tap(HIT_EXIT_ITEM, 1);
    expect(g_app.panel == PANEL_NONE && !g_app.quit, "Cancel");
    tap(HIT_MENU_BUTTON, -2);
    expect(g_app.panel == PANEL_MENU, "the three lines open the menu");
    press(HidNpadButton_B);
    expect(g_app.panel == PANEL_NONE, "B closes it");
}

void sizeScenes(void)
{
    sizeByTouchAndButtons();
    cellsByTouchAndButtons();
}
