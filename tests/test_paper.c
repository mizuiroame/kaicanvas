// SPDX-License-Identifier: AGPL-3.0-or-later
// The paper, easy to find: new notebooks start blank, the New notebook panel
// chooses another, and the + menu's page group goes to this page's paper.
#include <string.h>
#include <time.h>

#include "app.h"
#include "cutdisk.h"
#include "helpers.h"

#define FOLDER TMP_ROOT "/paper"

static App g_app;
static uint64_t g_now = 1000000000ull;

static bool settled(void)
{
    for (int i = 0; i < 3000 && (saverState() != SAVER_ALL_SAVED || !canvasReady(&g_app)); i++) {
        struct timespec t = {0, 2000000};  // The saver's thread works meanwhile.
        nanosleep(&t, NULL);
        g_now += 16666667;
        PadInput none = {.seconds = 1.0f / 60};
        appHandlePad(&g_app, &none, g_now);
        appUpdate(&g_app, g_now);
    }
    return saverState() == SAVER_ALL_SAVED && canvasReady(&g_app);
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

static bool inMenu(MenuItem item)
{
    MenuItem rows[MENU_COUNT];
    int n = appMenuRows(&g_app, rows);
    for (int i = 0; i < n; i++)
        if (rows[i] == item)
            return true;
    return false;
}

static void names(void)
{
    Prefs p;
    prefsDefaults(&p);
    CHECK(p.new_paper == PAPER_PLAIN && !strcmp(paperName(PAPER_PLAIN), "Blank"));
    for (int i = 0; i < PAPER_COUNT; i++)
        CHECK(paperName((Paper)i)[0]);
}

static void inApp(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    appOpenPanel(&g_app, PANEL_NEW);
    int paper = rowOf("Paper");
    CHECK(paper >= 0 && g_app.prefs.new_paper == PAPER_PLAIN);
    appPanelActivate(&g_app, paper, 1);
    CHECK(g_app.prefs.new_paper == PAPER_RULED);
    appPanelActivate(&g_app, paper, -1);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled() && g_app.canvas.page.paper == PAPER_PLAIN);
    appOpenMenu(&g_app);
    CHECK(!inMenu(MENU_PAGE_PAPER));  // In the page's group, not at the top.
    appMenuChosen(&g_app, MENU_GROUP_PAGE);
    CHECK(inMenu(MENU_PAGE_PAPER));
    appMenuChosen(&g_app, MENU_PAGE_PAPER);
    CHECK(g_app.panel == PANEL_TOOLS && g_app.tools_paper && *appPanelCursor(&g_app) == rowOf("Paper"));
    appPanelActivate(&g_app, *appPanelCursor(&g_app), 1);
    appPanelActivate(&g_app, *appPanelCursor(&g_app), 1);
    CHECK(g_app.canvas.page.paper == PAPER_GRID && rowOf("Cell size") < 0 && rowOf("Page size") > 0);
    appPanelBack(&g_app);  // Back to the + menu's Page, on its row.
    CHECK(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_PAGE && inMenu(MENU_PAGE_PAPER));
    g_app.panel = PANEL_NONE;
    CHECK(settled() && appFree(&g_app));
}

void testPaper(void)
{
    names();
    inApp();
}
