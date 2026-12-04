// SPDX-License-Identifier: AGPL-3.0-or-later
// Renders KaiCanvas' screens on the PC, driven by the same button, stick and
// touch code as on the console, with the real saver on a folder of its own.
// Every touch target must be reachable, and what each control does is
// checked by button and by touch. Problems make it fail.
//   run from tests/preview/build: ./preview <out folder>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "buttons.h"
#include "font.h"
#include "lang.h"
#include "languages.h"
#include "pagesize.h"
#include "previewkit.h"
#include "theme.h"
#include "update_host.h"

extern int g_sim_inits, g_sim_exits;

// KAICANVAS_LANG names a language ("de"): every screen is drawn in it, to see what doesn't fit.
static const char *g_lang;
extern uint32_t g_sim_sides;

// --- Scenes ---

static void drawWriting(void)
{
    for (int row = 0; row < 4; row++)
        for (int word = 0; word < 4; word++)
            fingerStroke(230 + word * 230, 190 + row * 85, 400 + word * 230, 190 + row * 85, 18);
    tap(HIT_TOOL, TOOL_MARKER);
    fingerStroke(225, 275, 420, 275, 0);
    tap(HIT_COLOR, 2);
    fingerStroke(455, 360, 640, 360, 0);
    tap(HIT_TOOL, TOOL_PEN);
    tap(HIT_COLOR, 2);
    fingerStroke(230, 530, 1000, 530, 30);
    tap(HIT_COLOR, 1);
}

static void libraryScenes(void)
{
    settle();
    shot("01-library-empty");
    tap(HIT_BOOK, 0);
    expect(g_app.panel == PANEL_NEW, "a tap on New opens it");
    shot("02-new-notebook");
    tap(HIT_ROW_STEP, panelRow("Format") * 2 + 1);
    expect(g_app.prefs.new_w == pageFormatAt(1)->w, "the right half steps the format");
    tap(HIT_ROW_STEP, panelRow("Format") * 2);
    expect(g_app.prefs.new_w == pageFormatAt(0)->w, "the left half steps it back");
    press(HidNpadButton_B);
    expect(g_app.panel == PANEL_NONE, "B closes it");
    tap(HIT_BOOK, 0);
    touchAt(1, 20, 400, 0, 0);
    g_now += 60000000;
    liftFinger();
    expect(g_app.panel == PANEL_NONE, "a tap outside closes it");
}

static void canvasTouchScenes(void)
{
    newNotebook("Física: ondas");
    shot("10-canvas-empty");
    drawWriting();
    settle();
    expect(shownNow() == 19, "each stroke is an item");
    shot("11-canvas-writing");
    int before = shownNow();
    tap(HIT_UNDO, 0);
    expect(shownNow() == before - 1, "the undo button");
    tap(HIT_REDO, 0);
    expect(shownNow() == before, "the redo button");
    press(HidNpadButton_Y);
    expect(shownNow() == before - 1, "Y undoes");
    press(HidNpadButton_X);
    expect(shownNow() == before, "X redoes");
    tap(HIT_TOOL, TOOL_ERASER);
    fingerStroke(240, 520, 300, 545, 0);
    expect(shownNow() == before - 1, "the eraser takes a stroke whole");
    shot("12-canvas-eraser");
    tap(HIT_UNDO, 0);
    expect(shownNow() == before, "and undo brings it back");
    tap(HIT_TOOL, TOOL_PEN);
    // Two fingers: no stroke, and the zoom changes.
    touchAt(1, 600, 400, 0, 0);
    touchAt(2, 600, 400, 700, 400);
    for (int i = 0; i < 40; i++)
        touchAt(2, 600 - i * 3, 400 - i, 700 + i * 3, 400 + i);
    liftFinger();
    expect(shownNow() == before && viewportPercent(&g_app.canvas.view) > 200, "two fingers zoom and don't draw");
    for (int i = 0; i < 20; i++) {
        g_now += FRAME_NS;
        appUpdate(&g_app, g_now);
    }
    shot("13-canvas-zoomed");
    tap(HIT_ZOOM, 0);
    expect(viewportPercent(&g_app.canvas.view) == 100, "the percent fits the page");
    tap(HIT_ZOOM, 1);
    expect(viewportPercent(&g_app.canvas.view) == 125, "+ zooms in");
    tap(HIT_ZOOM, -1);
    expect(viewportPercent(&g_app.canvas.view) == 100, "- zooms out");
    tap(HIT_TOOL, TOOL_HAND);
    tap(HIT_ZOOM, 1);
    tap(HIT_ZOOM, 1);
    tap(HIT_ZOOM, 1);
    float x = g_app.canvas.view.x;
    fingerStroke(600, 400, 500, 350, 0);
    expect(g_app.canvas.view.x < x && shownNow() == before, "the hand moves the page");
    tap(HIT_ZOOM, 0);
    tap(HIT_TOOL, TOOL_PEN);
    int width = g_app.prefs.pen_width;
    tap(HIT_WIDTH, 1);
    expect(g_app.prefs.pen_width == width + 1, "+ widens");
    tap(HIT_WIDTH, 0);
    expect(g_app.prefs.pen_width == width, "- narrows");
}

static void hold(uint64_t pressed, uint64_t held, int lx, int ly, int rx, int ry, int frames)
{
    for (int i = 0; i < frames; i++) {
        PadInput pad = {.pressed = i == 0 ? pressed : 0, .held = held, .lx = lx, .ly = ly, .rx = rx, .ry = ry,
                        .seconds = 1.0f / 60};
        frame(&pad);
    }
}

static void canvasPadScenes(void)
{
    int before = shownNow();
    hold(0, 0, 20000, -16000, 0, 0, 10);
    expect(g_app.canvas.cursor_shown, "the left stick shows the cursor");
    hold(HidNpadButton_ZR, HidNpadButton_ZR, 24000, 8000, 0, 0, 30);
    expect(g_app.canvas.stroke == STROKE_INK, "ZR draws while held");
    draw();
    shot("14-canvas-stick-drawing");
    hold(0, 0, 0, 0, 0, 0, 2);
    expect(shownNow() == before + 1, "and it ends when let go");
    hold(HidNpadButton_A, HidNpadButton_A | HidNpadButton_StickL, -24000, -9000, 0, 0, 40);
    expect(g_app.canvas.straight, "the stick pressed in: a straight line");
    hold(0, HidNpadButton_A | HidNpadButton_StickL, 0, 0, 0, 0, 1);
    hold(0, HidNpadButton_StickL, 0, 0, 0, 0, 1);
    expect(shownNow() == before + 2, "A draws too");
    const Page *p = &g_app.canvas.page;
    expect(p->items[p->item_count - 1].count == 2, "it has two points");
    hold(0, HidNpadButton_ZL, 0, 0, 0, 30000, 30);
    expect(viewportPercent(&g_app.canvas.view) > 130, "ZL and the right stick zoom");
    float y = g_app.canvas.view.y;
    hold(0, 0, 0, 0, 0, -30000, 20);
    expect(g_app.canvas.view.y < y, "the right stick pans");
    press(HidNpadButton_StickR);
    expect(viewportPercent(&g_app.canvas.view) == 100, "the right stick pressed in fits the page");
    int width = g_app.prefs.pen_width, color = g_app.prefs.pen_color;
    press(HidNpadButton_Up);
    expect(g_app.prefs.pen_width == width + 1, "Up widens");
    press(HidNpadButton_Down);
    press(HidNpadButton_Right);
    expect(g_app.prefs.pen_color == color + 1 && g_app.prefs.pen_width == width, "Right changes the color");
    press(HidNpadButton_Left);
    expect(g_app.prefs.pen_color == color, "Left changes it back");
}

static void mouseAt(float x, float y, uint32_t buttons)
{
    MouseSample s = {(x - g_app.mouse.x), (y - g_app.mouse.y), 0, buttons};
    g_now += 5000000;
    appHandleMouse(&g_app, &s, 1, g_now);
}

static void clickOn(HitKind kind, int arg)
{
    const HitRegion *r = targetOf(kind, arg);
    expect(r != NULL, "the target to click is there");
    if (!r)
        return;
    float x = (float)r->x + (float)r->w / 2, y = (float)r->y + (float)r->h / 2;
    mouseAt(x, y, 0);
    mouseAt(x, y, MOUSE_DRAW);
    mouseAt(x, y, 0);
    draw();
}

static void mouseScenes(void)
{
    int before = shownNow();
    expect(!g_app.mouse.on && g_sim_inits == 0, "the mouse is off until it's asked for");
    mouseAt(600, 400, MOUSE_DRAW);
    expect(g_app.canvas.stroke == STROKE_NONE, "and off it does nothing");
    appMouseSet(&g_app, true);
    for (int i = 0; i < 30; i++)
        mouseAt(400 + (float)i * 10, 600 - (float)(i % 7), MOUSE_DRAW);
    expect(g_app.canvas.stroke == STROKE_INK, "its button draws while held");
    hold(0, 0, 0, 0, 0, 0, 3);
    expect(g_app.canvas.stroke == STROKE_INK, "whatever the pad does");
    shot("18-canvas-mouse");
    mouseAt(700, 600, 0);
    expect(g_app.canvas.stroke == STROKE_NONE && shownNow() == before + 1, "let go, it ends");
    clickOn(HIT_UNDO, 0);
    expect(shownNow() == before, "it clicks the controls");
    clickOn(HIT_REDO, 0);
    clickOn(HIT_TOOLS, 0);
    expect(g_app.panel == PANEL_TOOLS, "the three dots");
    shot("19-canvas-mouse-panel");
    clickOn(HIT_ROW_STEP, 1);
    expect(g_app.prefs.tool == TOOL_MARKER, "a panel's value");
    clickOn(HIT_ROW_STEP, 0);
    mouseAt(20, 400, MOUSE_DRAW);
    mouseAt(20, 400, 0);
    expect(g_app.panel == PANEL_NONE, "outside, it closes");
    MouseSample wheel = {.wheel = 1};
    for (int i = 0; i < 30; i++) {
        g_now += FRAME_NS;
        appHandleMouse(&g_app, &wheel, 1, g_now);
    }
    expect(viewportPercent(&g_app.canvas.view) > 130, "its wheel zooms");
    press(HidNpadButton_StickR);
    g_sim_sides = MOUSE_RIGHT;
    hold(HidNpadButton_ZR, HidNpadButton_ZR, 0, 0, 20000, 20000, 3);
    expect(g_app.canvas.stroke == STROKE_NONE && viewportPercent(&g_app.canvas.view) == 100,
           "ZR and the stick of the Joy-Con on the table aren't the pad's");
    g_sim_sides = 0;
    appMouseSet(&g_app, false);
    expect(g_sim_inits == 1 && g_sim_exits == 1, "started once, ended once");
}

// The row of item in the + menu's page shown, -1 if it isn't there.
int menuRowOf(MenuItem item)
{
    MenuItem rows[MENU_COUNT];
    int n = appMenuRows(&g_app, rows);
    for (int i = 0; i < n; i++)
        if (rows[i] == item)
            return i;
    return -1;
}

// An item of a group of the + menu, chosen by touch or by buttons.
void menuPick(MenuItem group, MenuItem item, bool by_touch)
{
    for (int i = 0; i < 1000 && by_touch && g_app.notices.count; i++) {  // A notice over a row would take its tap.
        g_now += FRAME_NS;
        NoticeView shown[NOTICE_STACK + 1];
        appUpdate(&g_app, g_now);
        noticeVisible(&g_app.notices, g_now, shown);
    }
    press(HidNpadButton_Plus);
    MenuItem pages[2] = {group, item};
    for (int k = 0; k < 2; k++) {
        int row = menuRowOf(pages[k]);
        expect(row >= 0, "the item is in the menu");
        if (by_touch) {
            tap(HIT_MENU_ITEM, row);
        } else {
            g_app.menu_cursor = row;
            press(HidNpadButton_A);
        }
    }
}

static void pagesScenes(void)
{
    press(HidNpadButton_R);
    settle();
    expect(g_app.canvas.info.page_count == 2 && g_app.canvas.page_index == 1, "R after the last page adds one");
    press(HidNpadButton_R);
    expect(g_app.canvas.info.page_count == 2, "but not after an empty one");
    fingerStroke(300, 300, 600, 400, 40);
    tap(HIT_PAGE, 1);
    settle();
    expect(g_app.canvas.info.page_count == 3, "the page button adds one too");
    tap(HIT_PAGE, -1);
    settle();
    expect(g_app.canvas.page_index == 1 && shownNow() == 1, "the button before");
    press(HidNpadButton_L);
    settle();
    expect(g_app.canvas.page_index == 0, "L goes to the page before");
    press(HidNpadButton_Minus);
    expect(g_app.panel == PANEL_TOOLS, "- opens the tools");
    shot("15-canvas-tools");
    press(HidNpadButton_Minus);
    Paper paper = g_app.canvas.page.paper;
    menuPick(MENU_GROUP_PAGE, MENU_PAGE_PAPER, false);
    expect(g_app.panel == PANEL_TOOLS && g_app.tools_paper, "+ > Page > This page's paper");
    g_app.rows_cursor = panelRow("Paper");
    press(HidNpadButton_Right);
    expect(g_app.canvas.page.paper == (paper + 1) % PAPER_COUNT, "Right changes the paper");
    press(HidNpadButton_StickRLeft);
    expect(g_app.canvas.page.paper == paper, "the right stick's left, as the d-pad's, in a panel");
    press(HidNpadButton_StickRRight);
    expect(g_app.canvas.page.paper == (paper + 1) % PAPER_COUNT, "and its right");
    shot("15b-paper-page");
    press(HidNpadButton_B);
    expect(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_PAGE, "B: back to the Page group");
    press(HidNpadButton_B);
    press(HidNpadButton_B);
    expect(g_app.panel == PANEL_NONE, "and out");
    shot("16-canvas-grid");
    menuPick(MENU_GROUP_PAGE, MENU_PAGE_PAPER, true);
    tap(HIT_ROW_STEP, panelRow("Paper") * 2);
    expect(g_app.canvas.page.paper == paper, "the left half changes it back");
    tap(HIT_PANEL_BACK, -2);
    expect(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_PAGE, "its Back pill: the Page group");
    tap(HIT_PANEL_BACK, -2);
    draw();
    const HitRegion *out = uiHitFind(1260, 400);
    expect(out && out->kind == HIT_OVERLAY_OUT, "the right edge is outside the menu");
    touchAt(1, 1260, 400, 0, 0);
    g_now += 60000000;
    liftFinger();
    expect(g_app.panel == PANEL_NONE, "a tap outside closes the menu");
    tap(HIT_TOOLS, 0);
    expect(g_app.panel == PANEL_TOOLS, "the three dots open the tool's panel");
    tap(HIT_ROW_STEP, 1);
    expect(g_app.prefs.tool == TOOL_MARKER, "the tool");
    tap(HIT_ROW_STEP, 0);
    tap(HIT_ROW_STEP, 1 * 2 + 1);
    tap(HIT_ROW_STEP, 1 * 2);
    tap(HIT_ROW_STEP, 2 * 2 + 1);
    tap(HIT_ROW_STEP, 2 * 2);
    press(HidNpadButton_Minus);
    expect(g_app.panel == PANEL_NONE, "- closes the tools");
    menuPick(MENU_GROUP_PAGE, MENU_CLEAR_PAGE, true);
    expect(g_app.panel == PANEL_CONFIRM, "clearing asks");
    shot("17-confirm-clear");
    press(HidNpadButton_A);
    expect(g_app.panel == PANEL_NONE && shownNow() > 0, "Cancel is the one chosen");
    int before = shownNow();
    menuPick(MENU_GROUP_PAGE, MENU_CLEAR_PAGE, false);
    tap(HIT_CONFIRM_ITEM, 0);
    expect(shownNow() == 0, "cleared");
    press(HidNpadButton_Y);
    expect(shownNow() == before, "and undone in one step");
    tap(HIT_PAGE, 1);
    settle();
    menuPick(MENU_GROUP_PAGE, MENU_DELETE_PAGE, true);
    tap(HIT_CONFIRM_ITEM, 0);
    settle();
    expect(g_app.canvas.info.page_count == 2, "a page deleted");
    tap(HIT_PAGE, -1);
    settle();
}

// Frames go by until the newest notice is format (English, shown with T()) with its values. False after 10 seconds.
static bool noticeSays(const char *format, ...)
{
    char want[NOTICE_TEXT_MAX];
    va_list args;
    va_start(args, format);
    vsnprintf(want, sizeof(want), T(format), args);
    va_end(args);
    for (int i = 0; i < 2000; i++) {
        if (g_app.notices.count && !strcmp(g_app.notices.items[0].text, want))
            return true;
        struct timespec t = {0, 5000000};
        nanosleep(&t, NULL);
        g_now += FRAME_NS;
        appUpdate(&g_app, g_now);
    }
    return false;
}

static bool exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

// A page, and then every page, saved as pictures from the + menu.
static void exportScenes(void)
{
    tap(HIT_EXPORT, 0);
    expect(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_EXPORT, "the strip's Export: its group");
    shot("24a-export-from-strip");
    tap(HIT_MENU_ITEM, menuRowOf(MENU_EXPORT_PAGE));
    expect(g_app.panel == PANEL_NONE, "the menu closes");
    expect(noticeSays("Saved as a picture in exports: %s", "Fisica_ ondas p1.png"), "a page saved");
    expect(exists("home/exports/Fisica_ ondas p1.png"), "its file, with a plain name");
    shotWithNotices("24-exported");
    PadInput zl_plus = {.pressed = HidNpadButton_Plus, .held = HidNpadButton_Plus | HidNpadButton_ZL, .seconds = 1.0f / 60};
    frame(&zl_plus);
    expect(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_GROUP_EXPORT, "ZL and +: Export");
    g_app.menu_cursor = menuRowOf(MENU_EXPORT_NOTEBOOK);
    press(HidNpadButton_A);
    expect(noticeSays("%d pictures saved in exports, the first one: %s", 2, "Fisica_ ondas p1 (2).png"), "every page saved");
    expect(exists("home/exports/Fisica_ ondas p1 (2).png") && exists("home/exports/Fisica_ ondas p2.png"),
           "next to the first, none replaced");
    menuPick(MENU_GROUP_EXPORT, MENU_PDF_PAGE, true);
    expect(noticeSays("Saved as a PDF in exports: %s", "Fisica_ ondas p1.pdf"), "a page as a PDF, by touch");
    expect(exists("home/exports/Fisica_ ondas p1.pdf"), "its file");
    menuPick(MENU_GROUP_EXPORT, MENU_PDF_NOTEBOOK, false);
    expect(noticeSays("Saved as a PDF in exports: %s", "Fisica_ ondas.pdf"), "the notebook as a PDF, by buttons");
    shotWithNotices("24b-exported-pdf");
    menuPick(MENU_GROUP_EXPORT, MENU_PDF_NOTEBOOK, true);
    expect(noticeSays("Saved as a PDF in exports: %s", "Fisica_ ondas (2).pdf"), "again: next to it, by touch");
    menuPick(MENU_GROUP_EXPORT, MENU_PDF_PAGE, false);
    expect(noticeSays("Saved as a PDF in exports: %s", "Fisica_ ondas p1 (2).pdf"), "a page, by buttons");
}

static void settingsPage(int row, const char *name, bool by_touch)
{
    if (by_touch)
        tap(HIT_ROW, row);
    else
        press(HidNpadButton_A);
    expect(g_app.settings_page == SET_LIBRARY + row, "a row opens its page");
    shot(name);
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows);
    for (int i = 0; i < n; i++) {  // Each value there and back, by touch and by buttons.
        if (rows[i].kind != ROW_STEP)
            continue;
        Prefs before = g_app.prefs;
        tap(HIT_ROW_STEP, i * 2 + 1);
        Prefs changed = g_app.prefs;
        tap(HIT_ROW_STEP, i * 2);
        expect(memcmp(&before, &changed, sizeof(before)) && !memcmp(&before, &g_app.prefs, sizeof(before)),
               "a value changes and goes back by touch");
        g_app.settings_cursor = i;
        press(HidNpadButton_Right);
        expect(!memcmp(&changed, &g_app.prefs, sizeof(before)), "the same by buttons");
        press(HidNpadButton_Left);
        expect(!memcmp(&before, &g_app.prefs, sizeof(before)), "and back");
    }
}

// About: its credits, and what the update check says, by touch and by buttons.
static void aboutScenes(void)
{
    g_app.settings_cursor = 3;
    press(HidNpadButton_A);
    expect(g_app.settings_page == SET_ABOUT, "About");
    tap(HIT_ROW, 0);
    expect(g_app.settings_page == SET_CREDITS, "its credits");
    shot("38-settings-credits");
    press(HidNpadButton_B);
    expect(g_app.settings_page == SET_ABOUT && g_app.settings_cursor == 0, "B back to About");
    tap(HIT_ROW, 0);
    tap(HIT_PANEL_BACK, -2);
    expect(g_app.settings_page == SET_ABOUT, "and its Back pill");
    tap(HIT_ROW, 2);
    int checks, installs;
    updateHostAsked(&checks, &installs);
    expect(checks == 1 && installs == 0, "New version looks now");
    updateHostSet(UPDATE_FOUND, UPDATE_PLACE_LOOSE, "v0.2.0", "", 0);
    appUpdate(&g_app, g_now);
    expect(noticeSays("KaiCanvas %s is out: Settings > About installs it.", "0.2.0"), "a new version is said");
    shotWithNotices("39-about-update-found");
    g_app.settings_cursor = 2;
    press(HidNpadButton_A);
    updateHostAsked(&checks, &installs);
    expect(installs == 1, "A installs it");
    updateHostSet(UPDATE_DOWNLOADING, UPDATE_PLACE_LOOSE, "v0.2.0", "", 0.37f);
    shot("3a-about-update-downloading");
    updateHostSet(UPDATE_INSTALLED, UPDATE_PLACE_LOOSE, "v0.2.0", "", 1);
    appUpdate(&g_app, g_now);
    expect(noticeSays("KaiCanvas %s is installed: it runs from the next start.", "0.2.0"), "and says when it's in place");
    shotWithNotices("3b-about-update-installed");
    updateFetchInit("sdmc:/switch/kaicanvas/KaiCanvas.nro");
    tap(HIT_PANEL_BACK, -2);
    expect(g_app.settings_page == SET_MAIN && g_app.settings_cursor == 3, "back to Settings");
}

static void settingsScenes(void)
{
    static const char *const NAMES[4] = {"31-settings-library", "32-settings-drawing", "33-settings-display",
                                         "34-settings-about"};
    press(HidNpadButton_Plus);
    MenuItem items[MENU_COUNT];
    int n = appMenuRows(&g_app, items);
    for (int i = 0; i < n; i++)
        if (items[i] == MENU_SETTINGS)
            g_app.menu_cursor = i;
    press(HidNpadButton_A);
    expect(g_app.panel == PANEL_SETTINGS, "Settings from the menu");
    shot("30-settings");
    for (int page = 0; page < 4; page++) {
        g_app.settings_cursor = page;
        settingsPage(page, NAMES[page], page % 2);
        if (page % 2)
            press(HidNpadButton_B);
        else
            tap(HIT_PANEL_BACK, -2);
        expect(g_app.settings_page == SET_MAIN && g_app.settings_cursor == page, "back to the row it was opened from");
    }
    aboutScenes();
    tap(HIT_ROW, 2);
    const char *chosen = g_lang ? g_lang : "es";  // Spanish, or the language this run is drawn in.
    char before[sizeof(g_app.prefs.language)];
    snprintf(before, sizeof(before), "%s", g_app.prefs.language);
    g_app.settings_cursor = 0;
    press(HidNpadButton_Right);
    expect(strcmp(g_app.prefs.language, before) && g_app.panel == PANEL_SETTINGS,
           "right goes to the next language, as in the other Kai apps");
    shot("35-language-next");
    press(HidNpadButton_Left);
    expect(!strcmp(g_app.prefs.language, before), "left goes back to it");
    for (int i = 0; i < languagesCount() && strcmp(g_app.prefs.language, chosen); i++)
        press(HidNpadButton_Right);
    expect(!strcmp(g_app.prefs.language, chosen) && g_app.panel == PANEL_SETTINGS, "the language chosen");
    shot("36-settings-display-es");
    tap(HIT_ROW, 3);
    expect(g_app.panel == PANEL_PICK && g_app.pick == PICK_BACKGROUND, "the backgrounds' list");
    shot("37-pick-background");
    press(HidNpadButton_B);
    press(HidNpadButton_B);
    press(HidNpadButton_B);
    expect(g_app.panel == PANEL_NONE, "B closes Settings");
}

static void spanishScenes(void)
{
    shot("40-canvas-es");
    press(HidNpadButton_Minus);
    shot("41-canvas-tools-es");
    press(HidNpadButton_B);
    press(HidNpadButton_Plus);
    shot("42-menu-es");
    press(HidNpadButton_B);
    g_app.prefs.toolbar_right = true;
    g_app.prefs.canvas_help = false;
    g_app.prefs.hand_zone = 2;
    g_now += FRAME_NS;
    appUpdate(&g_app, g_now);
    shot("43-canvas-right-no-help");
    int before = shownNow();
    fingerStroke(300, 600, 600, 600, 0);
    expect(shownNow() == before, "the hand's zone doesn't draw");
    g_app.prefs.toolbar_right = false;
    g_app.prefs.hand_zone = 0;
    g_app.prefs.canvas_help = true;
    g_now += FRAME_NS;
    appUpdate(&g_app, g_now);
    draw();
}

static void backToLibrary(void)
{
    tap(HIT_BACK, -2);
    settle();
    expect(g_app.view == VIEW_LIBRARY && g_app.shown_count == 1, "Back goes to the library, with the notebook");
    expect(g_app.books[0].entry.thumb.pixels != NULL, "and its first page as its cover");
}

static void manyNotebooks(void)
{
    static const char *const TITLES[] = {"Álgebra lineal", "Ideas", "日本語", "Diario de laboratorio con un título muy largo",
                                         "Mapa", "Lista", "Cálculo", "Historia", "Química", "Dibujos", "Bocetos", "Viaje",
                                         "Recetas", "Poemas"};
    for (size_t i = 0; i < sizeof(TITLES) / sizeof(TITLES[0]); i++) {
        pageDimensions((PageSize)(i % SIZE_COUNT), &g_app.prefs.new_w, &g_app.prefs.new_h);
        g_app.prefs.new_paper = (Paper)(i % PAPER_COUNT);
        newNotebook(TITLES[i]);
        fingerStroke(500, 250 + (float)i * 10, 760, 300, 40);
        fingerStroke(520, 400, 740, 420 + (float)i * 5, -60);
        press(HidNpadButton_B);
        settle();
    }
    FILE *f = fopen("home/notebooks/nb-00000BAD.kcv", "w");  // Not a notebook.
    fprintf(f, "nothing");
    fclose(f);
    appLibraryScan(&g_app);
    settle();
    expect(g_app.shown_count == 16, "all of them, and the bad one");
    shot("50-library-es");
    for (int i = 0; i < 3; i++)
        press(HidNpadButton_Down);
    shot("51-library-scrolled-es");
    expect(g_app.scroll > 0, "the cursor scrolls the list");
    touchAt(1, 600, 300, 0, 0);
    for (int i = 0; i < 20; i++)
        touchAt(1, 600, 300 + (float)i * 20, 0, 0);
    liftFinger();
    expect(g_app.scroll == 0, "a finger drags it");
    tap(HIT_SORT, -2);
    expect(g_app.prefs.sort_by_name, "the Sort button");
    shot("52-library-by-name-es");
    press(HidNpadButton_Minus);
    expect(!g_app.prefs.sort_by_name, "- sorts");
}

static int cellOf(const char *title)
{
    for (int i = 0; i < appLibraryCells(&g_app); i++) {
        const Notebook *b = appLibraryAt(&g_app, i);
        if (b && !strcmp(b->entry.title, title))
            return i;
    }
    return -1;
}

static void libraryActions(void)
{
    g_app.cursor = cellOf("Ideas");
    press(HidNpadButton_X);
    expect(g_app.panel == PANEL_OPTIONS, "X opens its options");
    shot("53-options-es");
    g_preview_typed = "Ideas sueltas";
    press(HidNpadButton_A);
    settle();
    expect(cellOf("Ideas sueltas") >= 0, "renamed");
    tap(HIT_BOOK_OPTIONS, cellOf("Ideas sueltas"));
    expect(g_app.panel == PANEL_OPTIONS, "the three dots open them too");
    tap(HIT_ROW, 1);
    settle();
    char copy[96];
    snprintf(copy, sizeof(copy), T("%s (copy)"), "Ideas sueltas");  // In the language in use.
    expect(cellOf(copy) >= 0, "duplicated");
    g_app.cursor = cellOf(copy);
    press(HidNpadButton_Plus);
    tap(HIT_MENU_ITEM, 1);
    expect(g_app.menu_page == MENU_GROUP_NOTEBOOK, "its group in the + menu");
    tap(HIT_MENU_ITEM, 2);
    expect(g_app.panel == PANEL_CONFIRM, "the trash asks");
    shot("54-confirm-trash-es");
    tap(HIT_CONFIRM_ITEM, 0);
    settle();
    expect(cellOf(copy) < 0, "trashed");
    press(HidNpadButton_ZR);
    settle();
    expect(g_app.tab == TAB_RECENTS && g_app.shown_count == RECENTS_MAX, "ZR: Recents, the last ten");
    shot("55-recents-es");
    tap(HIT_TAB, TAB_TRASH);
    settle();
    expect(g_app.tab == TAB_TRASH && g_app.shown_count == 1, "the Trash tab");
    shot("56-trash-es");
    tap(HIT_BOOK, 0);
    expect(g_app.panel == PANEL_OPTIONS, "there, A opens the options");
    shot("57-trash-options-es");
    tap(HIT_ROW, 0);
    settle();
    expect(g_app.shown_count == 0, "put back");
    shot("58-trash-empty-es");
    press(HidNpadButton_B);
    settle();
    expect(g_app.tab == TAB_NOTEBOOKS && cellOf(copy) >= 0, "B: the notebooks, with it");
    g_app.cursor = cellOf(copy);
    press(HidNpadButton_X);
    g_app.rows_cursor = 2;
    press(HidNpadButton_A);
    tap(HIT_CONFIRM_ITEM, 0);
    settle();
    press(HidNpadButton_ZL);
    settle();
    press(HidNpadButton_A);
    g_app.rows_cursor = 1;
    press(HidNpadButton_A);
    tap(HIT_CONFIRM_ITEM, 0);
    settle();
    expect(g_app.shown_count == 0, "deleted for good");
    press(HidNpadButton_ZR);
    settle();
}

static void damagedNotebook(void)
{
    int cell = cellOf("Física: ondas");
    char path[600];
    if (cell < 0) {
        expect(false, "the notebook to damage is there");
        return;
    }
    snprintf(path, sizeof(path), "home/notebooks/%s.kcv", appLibraryAt(&g_app, cell)->entry.name);
    appLibraryActivate(&g_app, cell);  // Opened: its backup is made.
    settle();
    press(HidNpadButton_B);
    settle();
    FILE *f = fopen(path, "r+b");
    fseek(f, 4096, SEEK_SET);
    for (int i = 0; i < 3000; i++)
        fputc(0x66, f);
    fclose(f);
    cell = cellOf("Física: ondas");
    for (int i = 0; cell < 0 && i < appLibraryCells(&g_app); i++)
        if (appLibraryAt(&g_app, i) && appLibraryAt(&g_app, i)->entry.error == STORE_DAMAGED)
            cell = i;
    tap(HIT_BOOK, cell);
    settle();
    expect(g_app.view == VIEW_LIBRARY && g_app.panel == PANEL_CONFIRM && g_app.confirm == CONFIRM_RESTORE,
           "a damaged notebook offers its backup");
    shot("60-restore-es");
    tap(HIT_CONFIRM_ITEM, 0);
    for (int i = 0; i < 100; i++) {
        struct timespec t = {0, 5000000};
        nanosleep(&t, NULL);
        appUpdate(&g_app, g_now);
    }
    settle();
    draw();
    writePpm("61-restored-es");
    cell = cellOf("Física: ondas");
    tap(HIT_BOOK, cell);
    settle();
    expect(canvasReady(&g_app) && g_app.canvas.info.page_count == 2, "and it opens again");
    press(HidNpadButton_B);
    settle();
    tap(HIT_BOOK, cellOf(""));
    settle();
    expect(g_app.view == VIEW_LIBRARY, "a file that isn't a notebook isn't opened");
    draw();
    writePpm("62-not-a-notebook-es");
}

// Left while it's opening, and another opened at once: the one shown is the second.
static void impatient(void)
{
    int first = cellOf("Mapa"), second = cellOf("Lista");
    appLibraryActivate(&g_app, first);
    press(HidNpadButton_B);
    settle();
    appLibraryActivate(&g_app, cellOf("Mapa"));
    canvasLeave(&g_app);
    appLibraryActivate(&g_app, second >= 0 ? cellOf("Lista") : 0);
    settle();
    expect(canvasReady(&g_app) && !strcmp(g_app.canvas.info.title, "Lista"), "the notebook asked for last is the one open");
    press(HidNpadButton_B);
    settle();
}

static void tvScene(void)
{
    g_app.prefs.accent = 1;
    themeApply(1);
    g_app.sys = (SysInfo){.has_time = true, .hour = 21, .minute = 7, .has_battery = true, .battery_percent = 83, .charging = true};
    shot("70-library-accent-es");
    tap(HIT_BOOK, cellOf("Física: ondas"));
    settle();
    hold(0, 0, 10000, 5000, 0, 0, 20);
    shot("71-canvas-cursor-es");
    press(HidNpadButton_B);
    settle();
}

static void everyScene(void)
{
    libraryScenes();
    canvasTouchScenes();
    v1Scenes();
    toolScenes();
    layerScenes();
    canvasPadScenes();
    mouseScenes();
    pagesScenes();
    menuScenes();
    exportScenes();
    settingsScenes();
    spanishScenes();
    backToLibrary();
    manyNotebooks();
    libraryActions();
    damagedNotebook();
    impatient();
    tvScene();
    sizeScenes();
}

int main(int argc, char **argv)
{
    g_dir = argc > 1 ? argv[1] : "shots";
    if (!fontInit() || !appInit(&g_app, "home"))
        return 1;
    g_app.sys = (SysInfo){.has_time = true, .hour = 9, .minute = 41, .has_battery = true, .battery_percent = 64};
    updateFetchInit("sdmc:/switch/kaicanvas/KaiCanvas.nro");  // As main.c, without a look at the start.
    g_lang = getenv("KAICANVAS_LANG");
    if (g_lang) {
        snprintf(g_app.prefs.language, sizeof(g_app.prefs.language), "%s", g_lang);
        expect(languageUse(g_lang), "the language to draw in");
    }
    if (getenv("KAICANVAS_DEMO"))
        demoScenes();
    else
        everyScene();
    press(HidNpadButton_Plus);
    press(HidNpadButton_Plus);
    press(HidNpadButton_Plus);
    expect(g_app.quit, "+, + and + exit");
    expect(appFree(&g_app), "everything was saved");
    inkDrawExit();
    languageUse("en");
    fontExit();
    printf("%d checks, %d problems\n", g_expected, g_problems);
    return g_problems ? 1 : 0;
}
