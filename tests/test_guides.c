// SPDX-License-Identifier: AGPL-3.0-or-later
// Hiding the guides (paper.c, app_canvas.c, saver_jobs.c): the paper's lines
// go while drawing without changing the page, the toggle is kept, and
// pictures and PDFs have them or not as the setting says.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "app.h"
#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "inkview.h"
#include "stb_image.h"

#define FOLDER TMP_ROOT "/guides"
#define PICTURES FOLDER "/exports"

static App g_app;
static uint64_t g_now = 1000000000ull;

static void frame(void)
{
    struct timespec t = {0, 2000000};  // The saver's thread works meanwhile.
    nanosleep(&t, NULL);
    g_now += 16666667;
    PadInput none = {.seconds = 1.0f / 60};
    appHandlePad(&g_app, &none, g_now);
    appUpdate(&g_app, g_now);
}

static bool settled(void)
{
    for (int i = 0; i < 3000 && (saverState() != SAVER_ALL_SAVED || !canvasReady(&g_app)); i++)
        frame();
    return saverState() == SAVER_ALL_SAVED && canvasReady(&g_app);
}

static void points(void)
{
    InkPoint out[512];
    uint32_t color;
    Page page = {.w = INK_PT(960), .h = INK_PT(540), .paper = PAPER_GRID};
    InkBox all = {0, 0, page.w, page.h};
    CHECK(paperPoints(&page, all, out, 512, &color) > 0);
    page.guides_hidden = true;
    CHECK(paperPoints(&page, all, out, 512, &color) == 0);
    page.paper = PAPER_PLAIN, page.guides_hidden = false;
    CHECK(paperPoints(&page, all, out, 512, &color) == 0);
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

// How many pixels of the exported picture aren't white: the paper's lines, if they're there.
static long inked(const char *path)
{
    int w = 0, h = 0, channels;
    size_t size = 0;
    char *png = fileRead(path, 64 * 1024 * 1024, &size);
    unsigned char *px = png ? stbi_load_from_memory((unsigned char *)png, (int)size, &w, &h, &channels, 3) : NULL;
    long n = px ? 0 : -1;
    for (long i = 0; px && i < (long)w * h; i++)
        n += px[i * 3] < 250 || px[i * 3 + 1] < 250 || px[i * 3 + 2] < 250;
    stbi_image_free(px);
    free(png);
    return n;
}

// Waits for a picture other than skip's (NULL: any), and gives its path.
static bool exported(const char *skip, char *out, size_t size)
{
    for (int i = 0; i < 3000; i++) {
        DIR *d = opendir(PICTURES);
        bool found = false;
        struct dirent *e;
        while (d && !found && (e = readdir(d))) {
            snprintf(out, size, PICTURES "/%s", e->d_name);
            found = strstr(e->d_name, ".png") && !strstr(e->d_name, ".part") && (!skip || strcmp(out, skip));
        }
        if (d)
            closedir(d);
        if (found)
            return true;
        frame();
    }
    return false;
}

static void inApp(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    CHECK(!g_app.prefs.guides_hidden && g_app.prefs.export_guides);
    appOpenPanel(&g_app, PANEL_NEW);
    g_app.prefs.new_paper = PAPER_RULED;
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled() && g_app.canvas.page.paper == PAPER_RULED && !g_app.canvas.page.guides_hidden);
    appOpenMenu(&g_app);
    CHECK(!inMenu(MENU_GUIDES));  // In View.
    appMenuChosen(&g_app, MENU_GROUP_VIEW);
    CHECK(inMenu(MENU_GUIDES));
    appMenuChosen(&g_app, MENU_GUIDES);
    CHECK(g_app.prefs.guides_hidden && g_app.canvas.page.guides_hidden && g_app.canvas.page.paper == PAPER_RULED);
    // Pictures keep them while the setting says so, even with them hidden on the canvas.
    char first[300], second[300];
    canvasExport(&g_app, false);
    CHECK(exported(NULL, first, sizeof(first)) && inked(first) > 1000);
    g_app.prefs.export_guides = false;
    saverSetExportGuides(false);
    canvasExport(&g_app, false);
    CHECK(exported(first, second, sizeof(second)) && inked(second) == 0);
    saverSetExportGuides(true);
    CHECK(settled() && appFree(&g_app));
    // Kept: the next page opened has them hidden too, until the button shows them.
    CHECK(appInit(&g_app, FOLDER) && g_app.prefs.guides_hidden && !g_app.prefs.export_guides);
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled() && g_app.canvas.page.guides_hidden);
    canvasToggleGuides(&g_app);
    CHECK(!g_app.prefs.guides_hidden && !g_app.canvas.page.guides_hidden);
    CHECK(settled() && appFree(&g_app));
    saverSetExportGuides(true);
}

void testGuides(void)
{
    points();
    inApp();
}
