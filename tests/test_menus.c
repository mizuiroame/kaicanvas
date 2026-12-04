// SPDX-License-Identifier: AGPL-3.0-or-later
// The menus by how often things are used: Export and the layers one press or tap away, the + menu in groups
// with a Back that returns where it came from, the tool's own panel (−), the New notebook panel with any
// size, and this page's paper with cells of any size.
#include <string.h>
#include <time.h>

#include "app.h"
#include "buttons.h"
#include "cutdisk.h"
#include "helpers.h"
#include "pagesize.h"

#define FOLDER TMP_ROOT "/menus"

extern const char *g_preview_typed;
static App g_app;
static uint64_t g_now = 1000000000ull;

static bool settled(void)
{
    for (int i = 0; i < 3000 && (saverState() != SAVER_ALL_SAVED || !canvasReady(&g_app)); i++) {
        struct timespec t = {0, 2000000};
        nanosleep(&t, NULL);
        g_now += 16666667;
        PadInput none = {.seconds = 1.0f / 60};
        appHandlePad(&g_app, &none, g_now);
        appUpdate(&g_app, g_now);
    }
    return saverState() == SAVER_ALL_SAVED && canvasReady(&g_app);
}

static void press(uint64_t button, uint64_t held)
{
    PadInput pad = {.pressed = button, .held = button | held, .seconds = 1.0f / 60};
    g_now += 16666667;
    appHandlePad(&g_app, &pad, g_now);
}

static int rowOf(const char *label)
{
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows);
    for (int i = 0; i < n; i++)
        if (!strcmp(rows[i].label, label))
            return i;
    return -1;
}

static const char *valueOf(const char *label)
{
    static PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows), i = rowOf(label);
    return i >= 0 && i < n ? rows[i].value : "";
}

static int menuRow(MenuItem item)
{
    MenuItem rows[MENU_COUNT];
    int n = appMenuRows(&g_app, rows);
    for (int i = 0; i < n; i++)
        if (rows[i] == item)
            return i;
    return -1;
}

// Format, width, height, keeping the proportion, the paper and its cells; then the notebook as chosen.
static void newPanel(void)
{
    appOpenPanel(&g_app, PANEL_NEW);
    CHECK(g_app.rows_cursor == rowOf("Create") && !strcmp(valueOf("Format"), "Screen 16:9"));
    CHECK(!strcmp(valueOf("Page width"), "1920 px") && !strcmp(valueOf("Page height"), "1080 px") && rowOf("Cell size") < 0);
    appPanelActivate(&g_app, rowOf("Format"), 1);
    CHECK(!strcmp(valueOf("Format"), "Screen 4:3") && !strcmp(valueOf("Page width"), "1440 px"));
    appPanelActivate(&g_app, rowOf("Format"), -1);
    appPanelActivate(&g_app, rowOf("Keep proportion"), 1);
    CHECK(g_app.prefs.new_keep);
    g_preview_typed = "1280";
    appPanelActivate(&g_app, rowOf("Page width"), 0);  // A types it.
    CHECK(!strcmp(valueOf("Page width"), "1280 px") && !strcmp(valueOf("Page height"), "720 px"));
    CHECK(!strcmp(valueOf("Format"), "Custom"));
    g_preview_typed = "12x";
    appPanelActivate(&g_app, rowOf("Page height"), 0);  // Not a number: nothing changes, and it says so.
    CHECK(!strcmp(valueOf("Page height"), "720 px") && g_app.notices.count > 0);
    g_preview_typed = "99999";
    appPanelActivate(&g_app, rowOf("Page height"), 0);
    CHECK(!strcmp(valueOf("Page height"), "720 px"));
    appPanelActivate(&g_app, rowOf("Keep proportion"), 1);
    appPanelActivate(&g_app, rowOf("Page height"), 1);  // Free: by 10.
    CHECK(!strcmp(valueOf("Page height"), "730 px") && !strcmp(valueOf("Page width"), "1280 px"));
    // The paper goes through its list; cells of any size, by one or typed.
    for (int i = 0; i < PAPER_COUNT && g_app.prefs.new_paper != PAPER_PX16; i++)
        appPanelActivate(&g_app, rowOf("Paper"), 1);
    CHECK(g_app.prefs.new_paper == PAPER_PX16 && !strcmp(valueOf("Cell size"), "16 px"));
    appPanelActivate(&g_app, rowOf("Cell size"), -1);
    CHECK(!strcmp(valueOf("Paper"), "Pixels, cells of 15 px"));
    g_preview_typed = "20";
    appPanelActivate(&g_app, rowOf("Cell size"), 0);
    CHECK(pixelCellPixels(g_app.prefs.new_paper) == 20 && !strcmp(valueOf("Cells"), "64 \xC3\x97 36"));
    appPanelActivate(&g_app, rowOf("Page width"), 1);  // On cells: by a cell.
    CHECK(!strcmp(valueOf("Page width"), "1300 px"));
    // Pixel art: its size and its cells.
    for (int i = 0; i < pageFormatCount() && strcmp(valueOf("Format"), "Pixel art 32 x 32"); i++)
        appPanelActivate(&g_app, rowOf("Format"), 1);
    CHECK(!strcmp(valueOf("Page width"), "512 px") && g_app.prefs.new_paper == PAPER_PX16);
    CHECK(!strcmp(valueOf("Cells"), "32 \xC3\x97 32"));
    appPanelActivate(&g_app, rowOf("Format"), -1);
    CHECK(!strcmp(valueOf("Format"), "Pixel art 16 x 16") && g_app.prefs.new_paper == PAPER_PX16);
    appPanelActivate(&g_app, rowOf("Format"), -1);  // Back to a page: the cells go.
    CHECK(!strcmp(valueOf("Format"), "Letter") && g_app.prefs.new_paper == PAPER_PLAIN);
    for (int i = 0; i < pageFormatCount() && strcmp(valueOf("Format"), "Pixel art 32 x 32"); i++)
        appPanelActivate(&g_app, rowOf("Format"), 1);
    appPanelActivate(&g_app, rowOf("Create"), 0);
    g_app.panel = PANEL_NONE;
    CHECK(settled() && g_app.canvas.page.w == pageUnits(512) && g_app.canvas.page.h == pageUnits(512));
    CHECK(g_app.canvas.page.paper == PAPER_PX16 && pixelColumns(&g_app.canvas.page) == 32);
}

// This page's paper, from the + menu's Page: cells of any size, and Back to the Page group.
static void paperPage(void)
{
    appOpenMenu(&g_app);
    appMenuChosen(&g_app, MENU_GROUP_PAGE);
    g_app.menu_cursor = menuRow(MENU_PAGE_PAPER);
    press(HidNpadButton_A, 0);
    CHECK(g_app.panel == PANEL_TOOLS && g_app.tools_paper && !strcmp(valueOf("Page size"), "512 \xC3\x97 512 px"));
    g_preview_typed = "7";
    appPanelActivate(&g_app, rowOf("Cell size"), 0);
    CHECK(pixelCellPixels(g_app.canvas.page.paper) == 7 && pixelColumns(&g_app.canvas.page) == 73);
    press(HidNpadButton_B, 0);
    CHECK(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_PAGE &&
          g_app.menu_cursor == menuRow(MENU_PAGE_PAPER));
    press(HidNpadButton_B, 0);
    CHECK(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_TOP && g_app.menu_cursor == menuRow(MENU_GROUP_PAGE));
    press(HidNpadButton_B, 0);
    CHECK(g_app.panel == PANEL_NONE && settled());
}

// The + menu on the canvas: groups first, then the app's rows; no row it had is lost.
static void plusMenu(void)
{
    appOpenMenu(&g_app);
    static const MenuItem TOP[] = {MENU_GROUP_EXPORT, MENU_LAYERS, MENU_GROUP_PAGE, MENU_GROUP_VIEW, MENU_RENAME,
                                   MENU_LIBRARY, MENU_SETTINGS, MENU_EXIT};
    MenuItem rows[MENU_COUNT];
    int n = appMenuRows(&g_app, rows);
    CHECK(n == (int)(sizeof(TOP) / sizeof(TOP[0])));
    for (int i = 0; i < n && i < (int)(sizeof(TOP) / sizeof(TOP[0])); i++)
        CHECK(rows[i] == TOP[i]);
    appMenuChosen(&g_app, MENU_GROUP_EXPORT);
    CHECK(menuRow(MENU_EXPORT_PAGE) == 0 && menuRow(MENU_PDF_PAGE) == 1 && menuRow(MENU_EXPORT_NOTEBOOK) == 2 &&
          menuRow(MENU_PDF_NOTEBOOK) == 3);
    appMenuBack(&g_app);
    appMenuChosen(&g_app, MENU_GROUP_VIEW);
    CHECK(menuRow(MENU_GUIDES) == 0 && menuRow(MENU_SYMMETRY) == 1 && menuRow(MENU_FIT) == 2);
    appMenuChosen(&g_app, MENU_SYMMETRY);
    CHECK(g_app.panel == PANEL_TOOLS && g_app.tools_symmetry && g_app.tools_from == FROM_MENU);
    appPanelBack(&g_app);
    CHECK(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_VIEW);
    appMenuBack(&g_app);
    appMenuBack(&g_app);
    CHECK(g_app.panel == PANEL_NONE);
}

// Export straight from the strip or with ZL and +: its group, whose Back closes it; ZL and R, a new page.
static void oneAway(void)
{
    HitRegion tap = {.kind = HIT_EXPORT};
    appTapped(&g_app, &tap);
    CHECK(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_EXPORT && g_app.menu_direct);
    press(HidNpadButton_B, 0);
    CHECK(g_app.panel == PANEL_NONE);
    press(HidNpadButton_Plus, HidNpadButton_ZL);
    CHECK(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_EXPORT);
    press(HidNpadButton_A, 0);  // The page as a picture.
    CHECK(g_app.panel == PANEL_NONE && g_app.notices.count > 0);
    press(HidNpadButton_Plus, 0);
    CHECK(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_TOP && !g_app.menu_direct);
    press(HidNpadButton_B, 0);
    int pages = g_app.canvas.info.page_count;
    press(HidNpadButton_R, HidNpadButton_ZL);
    CHECK(g_app.canvas.info.page_count == pages + 1 && settled() && g_app.canvas.page_index == 1);
    tap.kind = HIT_PAGE_NEW;
    appTapped(&g_app, &tap);
    CHECK(g_app.canvas.info.page_count == pages + 2 && settled() && g_app.canvas.page_index == 2);
    CHECK(g_app.canvas.page.w == pageUnits(512) && pixelCellPixels(g_app.canvas.page.paper) == 7);  // As the one before.
    press(HidNpadButton_Minus, HidNpadButton_ZL);
    CHECK(g_app.panel == PANEL_TOOLS && g_app.tools_layers);
    press(HidNpadButton_B, 0);
    press(HidNpadButton_Minus, 0);  // The tool's own panel: no layers, paper or zoom in it.
    CHECK(g_app.panel == PANEL_TOOLS && !g_app.tools_layers && rowOf("Tool") == 0 && rowOf("Layers") < 0 &&
          rowOf("This page's paper") < 0 && rowOf("Fit the page to the screen") < 0);
    press(HidNpadButton_Minus, 0);
    CHECK(g_app.panel == PANEL_NONE && settled());
}

void testMenus(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    newPanel();
    paperPage();
    plusMenu();
    oneAway();
    CHECK(settled() && appFree(&g_app));
}
