// SPDX-License-Identifier: AGPL-3.0-or-later
// Colors changed by hand (hsv.c, inktools.c, app_panels.c): hue, saturation and
// brightness in whole steps, there and back the same; the palette's color
// changed for what's drawn next (not for what's drawn), kept in the settings,
// and its original back.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#include "app.h"
#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "hsv.h"

#define FOLDER TMP_ROOT "/color"

static void steps(void)
{
    CHECK(hsvToRgb((Hsv){0, 10, 10}) == 0xFF0000 && hsvToRgb((Hsv){8, 10, 10}) == 0x00FF00);
    CHECK(hsvToRgb((Hsv){16, 10, 10}) == 0x0000FF && hsvToRgb((Hsv){5, 0, 10}) == 0xFFFFFF);
    CHECK(hsvToRgb((Hsv){3, 7, 0}) == 0x000000 && hsvToRgb((Hsv){0, 0, 5}) == 0x808080);
    CHECK(hsvToRgb((Hsv){-1, 99, -4}) == 0 && hsvToRgb((Hsv){24, 10, 10}) == 0xFF0000);  // Out of range: kept in.
    int same = 0, all = 0;
    for (int h = 0; h < HSV_HUE_STEPS; h++)
        for (int s = 1; s <= HSV_LEVEL_STEPS; s++)
            for (int v = 1; v <= HSV_LEVEL_STEPS; v++) {
                Hsv back = hsvFromRgb(hsvToRgb((Hsv){h, s, v}));
                bool colorful = s * v >= 20;  // Paler or darker, 8 bits can't tell the hues apart.
                same += back.value == v && (!colorful || (back.hue == h && back.saturation == s));
                all++;
            }
    CHECK(same == all);
    Hsv gray = hsvFromRgb(0x7A7F87);
    CHECK(gray.value == 5 && gray.saturation == 1);
}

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

static const InkItem *lastItem(void)
{
    const Page *p = &g_app.canvas.page;
    return p->item_count ? &p->items[p->item_count - 1] : NULL;
}

static void stroke(float y)
{
    drawBegin(&g_app, 300, y, DRAW_BY_FINGER);
    for (int i = 1; i <= 10; i++)
        drawMove(&g_app, 300 + (float)i * 20, y);
    drawEnd(&g_app);
}

static bool openTools(void)
{
    appOpenPanel(&g_app, PANEL_TOOLS);
    return rowOf("Hue") >= 0 && rowOf("Saturation") >= 0 && rowOf("Brightness") >= 0;
}

// In the app: the rows change the chosen color, what's drawn next has it, what was drawn keeps its own.
static void inApp(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled());
    canvasSetTool(&g_app, TOOL_PEN);
    g_app.prefs.pen_color = 2;  // Red.
    stroke(200);
    uint32_t red = lastItem()->color;
    CHECK(red == 0xD92D2D && openTools() && rowOf("Original color") < 0);
    appPanelActivate(&g_app, rowOf("Hue"), 8);  // 120 degrees on: green.
    uint32_t now = toolColor(TOOL_PEN, 2);
    Hsv c = hsvFromRgb(now);
    CHECK(now != red && toolIsCustom(TOOL_PEN, 2) && g_app.prefs.pen_custom[2] == (int)(TOOL_CUSTOM | now));
    CHECK(c.hue == (hsvFromRgb(red).hue + 8) % HSV_HUE_STEPS && rowOf("Original color") >= 0);
    appPanelActivate(&g_app, rowOf("Brightness"), -3);
    CHECK(hsvFromRgb(toolColor(TOOL_PEN, 2)).value == c.value - 3);
    appPanelActivate(&g_app, rowOf("Saturation"), 99);
    CHECK(hsvFromRgb(toolColor(TOOL_PEN, 2)).saturation == HSV_LEVEL_STEPS);
    g_app.panel = PANEL_NONE;
    stroke(300);
    CHECK(lastItem()->color == toolColor(TOOL_PEN, 2) && g_app.canvas.page.items[0].color == red);
    CHECK(toolColor(TOOL_MARKER, 2) == 0x8FE9FF && !toolIsCustom(TOOL_MARKER, 2));  // The highlighter's apart.
    canvasSetTool(&g_app, TOOL_TEXT);
    g_app.prefs.text_color = 2;
    CHECK(toolColor(TOOL_TEXT, 2) == toolColor(TOOL_PEN, 2));  // Texts and shapes have the pen's palette.
    canvasSetTool(&g_app, TOOL_PEN);
    uint32_t kept = toolColor(TOOL_PEN, 2);
    CHECK(settled() && appFree(&g_app));
    // Kept in the settings, and read back.
    toolSetCustom(false, 2, 0);
    CHECK(appInit(&g_app, FOLDER) && toolColor(TOOL_PEN, 2) == kept);
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled() && openTools());
    appPanelActivate(&g_app, rowOf("Original color"), 0);
    CHECK(toolColor(TOOL_PEN, 2) == red && g_app.prefs.pen_custom[2] == 0 && rowOf("Original color") < 0);
    CHECK(appFree(&g_app));
}

// A tap on the chosen swatch opens the tools on its hue; on another, it's chosen as before.
static void swatch(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled());
    canvasSetTool(&g_app, TOOL_MARKER);
    g_app.prefs.marker_color = 1;
    appEditColor(&g_app);
    CHECK(g_app.panel == PANEL_TOOLS && *appPanelCursor(&g_app) == rowOf("Hue"));
    appPanelActivate(&g_app, rowOf("Hue"), 1);
    CHECK(toolIsCustom(TOOL_MARKER, 1) && !toolIsCustom(TOOL_PEN, 1) && g_app.prefs.marker_custom[1] != 0);
    CHECK(settled() && appFree(&g_app));
}

// Settings written by hand: only whole custom colors are taken.
static void settings(void)
{
    cutClean(FOLDER);
    mkdir(FOLDER, 0777);
    const char *text = "pen_custom_0 = 16777216\npen_custom_1 = 255\nmarker_custom_7 = 99999999\n"
                       "pen_custom_3 = -5\nmarker_custom_0 = 16777471\n# end\n";
    CHECK(fileReplace(FOLDER "/settings.txt", text, strlen(text)));
    Prefs p;
    prefsDefaults(&p);
    CHECK(prefsLoad(&p, FOLDER "/settings.txt"));
    CHECK(p.pen_custom[0] == TOOL_CUSTOM && p.pen_custom[1] == 255 && p.marker_custom[7] == 0 && p.pen_custom[3] == 0);
    CHECK(p.marker_custom[0] == (TOOL_CUSTOM | 0xFF));
    toolSetCustom(false, 1, p.pen_custom[1]);  // No TOOL_CUSTOM: the original.
    CHECK(!toolIsCustom(TOOL_PEN, 1) && toolColor(TOOL_PEN, 1) == 0x1F4FD8);
    toolSetCustom(false, 0, p.pen_custom[0]);
    CHECK(toolColor(TOOL_PEN, 0) == 0x000000 && toolIsCustom(TOOL_PEN, 0));
    toolSetCustom(false, 0, 0);
    CHECK(prefsSave(&p, FOLDER "/settings.txt"));
    Prefs q;
    prefsDefaults(&q);
    CHECK(prefsLoad(&q, FOLDER "/settings.txt") && !memcmp(q.pen_custom, p.pen_custom, sizeof(q.pen_custom)) &&
          !memcmp(q.marker_custom, p.marker_custom, sizeof(q.marker_custom)));
}

void testColor(void)
{
    steps();
    inApp();
    swatch();
    settings();
}
