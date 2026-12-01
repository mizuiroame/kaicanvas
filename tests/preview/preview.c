// SPDX-License-Identifier: AGPL-3.0-or-later
// Renders KaiCanvas' screens on the PC, driven by the same button, stick and
// touch code as on the console, with the real saver on a folder of its own.
// Every touch target must be reachable, and what each control does is
// checked by button and by touch. Problems make it fail.
//   run from tests/preview/build: ./preview <out folder>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "app.h"
#include "buttons.h"
#include "font.h"
#include "gfx.h"
#include "languages.h"
#include "theme.h"
#include "ui.h"
#include "ui_hit.h"

extern const char *g_preview_typed;

#define FRAME_NS 16666667ull
#define STEP_NS 300000000ull

static uint32_t g_pixels[GFX_FB_WIDTH * GFX_FB_HEIGHT];
static int g_problems, g_expected;
static const char *g_dir;
static uint64_t g_now = 1000000000ull;
static App g_app;

static void expectAt(int line, bool ok, const char *what)
{
    g_expected++;
    if (!ok) {
        printf("PREVIEW: line %d: %s\n", line, what);
        g_problems++;
    }
}
#define expect(ok, what) expectAt(__LINE__, ok, what)

// --- Pictures and targets ---

static void writePpm(const char *name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", g_dir, name);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", GFX_FB_WIDTH, GFX_FB_HEIGHT);
    for (int i = 0; i < GFX_FB_WIDTH * GFX_FB_HEIGHT; i++) {
        uint32_t p = g_pixels[i];
        unsigned char rgb[3] = {p & 0xFF, p >> 8 & 0xFF, p >> 16 & 0xFF};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void draw(void)
{
    gfxSetTarget(g_pixels, GFX_FB_WIDTH);
    uiDraw(&g_app, g_now);
    gfxSetTarget(NULL, 0);
}

static bool isBackground(const HitRegion *r)
{
    return r->kind == HIT_LIST || r->kind == HIT_OVERLAY_OUT || r->kind == HIT_CANVAS ||
           ((r->kind == HIT_MENU_ITEM || r->kind == HIT_ROW || r->kind == HIT_PICK) && r->arg < 0);
}

// Every target's middle must find that target (not one drawn over it). The ones under an open panel don't count.
static void checkTouch(const char *name)
{
    int first = 0;
    for (int i = 0; i < uiHitCount(); i++)
        if (uiHitAt(i)->kind == HIT_OVERLAY_OUT)
            first = i;
    for (int i = first; i < uiHitCount(); i++) {
        const HitRegion *r = uiHitAt(i);
        if (r->w <= 0 || r->h <= 0 || isBackground(r))
            continue;
        if (r->x < -1 || r->y < -1 || r->x + r->w > GFX_WIDTH + 1 || r->y + r->h > GFX_HEIGHT + 1 || r->w < 28 || r->h < 28) {
            // A library cell cut by the list's edge may be thin: it's whole once scrolled.
            if (r->kind != HIT_BOOK && r->kind != HIT_BOOK_OPTIONS) {
                printf("TOUCH: %s: kind %d arg %d at %d,%d %dx%d is off the screen or too small\n", name, r->kind, r->arg,
                       r->x, r->y, r->w, r->h);
                g_problems++;
            }
        }
        const HitRegion *found = uiHitFind(r->x + r->w / 2, r->y + r->h / 2);
        if (found && found->kind == HIT_NOTICE)
            continue;
        if (found != r && !(found && found->kind == r->kind && found->arg == r->arg)) {
            printf("TOUCH: %s: kind %d arg %d at %d,%d is covered by kind %d\n", name, r->kind, r->arg, r->x, r->y,
                   found ? (int)found->kind : -1);
            g_problems++;
        }
    }
    if (uiHitCount() >= HIT_MAX_REGIONS) {
        printf("TOUCH: %s: too many targets\n", name);
        g_problems++;
    }
}

static void shot(const char *name)
{
    g_app.notices = (Notices){0};
    draw();
    for (int i = 0; i < 100 && g_app.view == VIEW_CANVAS && g_app.canvas.tiles.missing > 0; i++)  // Until every tile is made.
        draw();
    checkTouch(name);
    writePpm(name);
}

// --- Buttons, sticks and fingers ---

static void frame(const PadInput *pad)
{
    g_now += FRAME_NS;
    appHandlePad(&g_app, pad, g_now);
    appUpdate(&g_app, g_now);
}

static void press(uint64_t buttons)
{
    g_now += STEP_NS;
    PadInput pad = {.pressed = buttons, .held = buttons, .seconds = 1.0f / 60};
    frame(&pad);
    PadInput none = {.seconds = 1.0f / 60};
    frame(&none);
    draw();  // The touch targets of what's now on screen.
}

static void touchAt(int count, float x1, float y1, float x2, float y2)
{
    g_now += 4000000;
    GestureSample s = {.count = count, .time_ns = g_now, .touches = {{1, x1, y1}, {2, x2, y2}}};
    appHandleTouch(&g_app, &s, 1, g_now);
}

static void liftFinger(void)
{
    touchAt(0, 0, 0, 0, 0);
    appUpdate(&g_app, g_now);
    g_now += STEP_NS;
    draw();
}

static const HitRegion *targetOf(HitKind kind, int arg)
{
    if (kind == HIT_BOOK || kind == HIT_BOOK_OPTIONS)  // Scrolled to, as a finger would.
        appLibraryScroll(&g_app, arg / LIBRARY_COLUMNS * UI_CELL_H - g_app.scroll);
    draw();
    for (int i = uiHitCount() - 1; i >= 0; i--) {
        const HitRegion *r = uiHitAt(i);
        if (r->kind == kind && (arg < -1 || r->arg == arg))
            return r;
    }
    return NULL;
}

// A tap on the target of kind and arg (-2: any), as a finger would: down, then up.
static void tapAt(int line, HitKind kind, int arg)
{
    const HitRegion *r = targetOf(kind, arg);
    if (!r) {
        printf("PREVIEW: line %d: no target of kind %d arg %d to tap\n", line, (int)kind, arg);
        g_problems++;
        return;
    }
    float x = (float)r->x + (float)r->w / 2, y = (float)r->y + (float)r->h / 2;
    touchAt(1, x, y, 0, 0);
    g_now += 60000000;
    liftFinger();
}
#define tap(kind, arg) tapAt(__LINE__, kind, arg)

static void fingerStroke(float x0, float y0, float x1, float y1, float bend)
{
    for (int i = 0; i <= 60; i++) {
        float t = (float)i / 60;
        touchAt(1, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t + bend * sinf(t * 6.2832f), 0, 0);
    }
    liftFinger();
}

// Waits for the saver, as frames go by.
static bool settledNow(void)
{
    return !g_app.listing && !g_app.canvas.opening && !g_app.canvas.loading && saverState() == SAVER_ALL_SAVED;
}

static void settle(void)
{
    for (int i = 0; i < 2000; i++) {
        struct timespec t = {0, 5000000};
        nanosleep(&t, NULL);
        g_now += FRAME_NS;
        appUpdate(&g_app, g_now);
        if (i >= 30 && settledNow())  // The library's own jobs say nothing until they're done.
            return;
    }
    expect(false, "the saver settles");
}

static int shownNow(void)
{
    return pageShown(&g_app.canvas.page);
}

// --- Scenes ---

static void newNotebook(const char *title)
{
    press(HidNpadButton_Y);
    expect(g_app.panel == PANEL_NEW, "Y opens New notebook");
    g_app.rows_cursor = 0;
    g_preview_typed = title;
    press(HidNpadButton_A);
    expect(!strcmp(g_app.new_title, title), "A on the title types it");
    g_app.rows_cursor = 3;
    press(HidNpadButton_A);
    settle();
    expect(g_app.view == VIEW_CANVAS && canvasReady(&g_app), "Create opens the canvas");
    draw();
}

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
    tap(HIT_ROW_STEP, 1 * 2 + 1);
    expect(g_app.prefs.new_size == SIZE_A4, "the right half steps the page size");
    tap(HIT_ROW_STEP, 1 * 2);
    expect(g_app.prefs.new_size == SIZE_SCREEN, "the left half steps it back");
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
    // The mouse, as it will be fed.
    MouseSample m[3] = {{.dx = 30, .tracking = true}, {.dx = 60, .buttons = MOUSE_DRAW, .tracking = true},
                        {.dx = 50, .dy = 20, .buttons = MOUSE_DRAW, .tracking = true}};
    appHandleMouse(&g_app, m, 3, g_now);
    hold(0, 0, 0, 0, 0, 0, 3);
    expect(g_app.canvas.stroke == STROKE_INK, "the mouse's button draws while held");
    MouseSample air = {.dx = 500, .buttons = MOUSE_DRAW}, up = {.tracking = true};
    float cx = g_app.canvas.cursor.x;
    appHandleMouse(&g_app, &air, 1, g_now);
    expect(g_app.canvas.cursor.x == cx, "in the air it doesn't move");
    appHandleMouse(&g_app, &up, 1, g_now);
    expect(g_app.canvas.stroke == STROKE_NONE && shownNow() == before + 3, "let go, it ends");
    MouseSample wheel = {.wheel = 1, .tracking = true};
    appHandleMouse(&g_app, &wheel, 1, g_now);
    expect(viewportPercent(&g_app.canvas.view) == 110, "its wheel zooms");
    press(HidNpadButton_StickR);
    expect(mouseRead(m) == 0 && !mouseInit(), "the console's mouse is off");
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
    Paper paper = g_app.canvas.page.paper;
    g_app.rows_cursor = 3;
    press(HidNpadButton_Right);
    expect(g_app.canvas.page.paper == (paper + 1) % PAPER_COUNT, "Right changes the paper");
    press(HidNpadButton_Minus);
    shot("16-canvas-grid");
    tap(HIT_TOOLS, 0);
    expect(g_app.panel == PANEL_TOOLS, "the three dots open them too");
    tap(HIT_ROW_STEP, 3 * 2);
    expect(g_app.canvas.page.paper == paper, "the left half changes it back");
    tap(HIT_ROW_STEP, 1);
    expect(g_app.prefs.tool == TOOL_MARKER, "the tool");
    tap(HIT_ROW_STEP, 0);
    tap(HIT_ROW_STEP, 1 * 2 + 1);
    tap(HIT_ROW_STEP, 1 * 2);
    tap(HIT_ROW_STEP, 2 * 2 + 1);
    tap(HIT_ROW_STEP, 2 * 2);
    tap(HIT_ROW, 5);
    expect(g_app.panel == PANEL_CONFIRM, "clearing asks");
    shot("17-confirm-clear");
    press(HidNpadButton_A);
    expect(g_app.panel == PANEL_NONE && shownNow() > 0, "Cancel is the one chosen");
    int before = shownNow();
    press(HidNpadButton_Minus);
    tap(HIT_ROW, 5);
    tap(HIT_CONFIRM_ITEM, 0);
    expect(shownNow() == 0, "cleared");
    press(HidNpadButton_Y);
    expect(shownNow() == before, "and undone in one step");
    tap(HIT_PAGE, 1);
    settle();
    press(HidNpadButton_Minus);
    tap(HIT_ROW, 6);
    tap(HIT_CONFIRM_ITEM, 0);
    settle();
    expect(g_app.canvas.info.page_count == 2, "a page deleted");
    tap(HIT_PAGE, -1);
    settle();
}

static void menuScenes(void)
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
        shot(rows[i] == MENU_GROUP_PAGE ? "21-menu-page" : "22-menu-notebook");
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
    tap(HIT_ROW, 2);
    tap(HIT_ROW, 0);
    expect(g_app.panel == PANEL_PICK, "the language's list");
    shot("35-pick-language");
    tap(HIT_PICK, 1);
    expect(!strcmp(g_app.prefs.language, "es") && g_app.panel == PANEL_SETTINGS, "Spanish");
    shot("36-settings-display-es");
    tap(HIT_ROW, 2);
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
        g_app.prefs.new_size = (PageSize)(i % SIZE_COUNT);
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
    expect(cellOf("Ideas sueltas (copia)") >= 0, "duplicated");
    g_app.cursor = cellOf("Ideas sueltas (copia)");
    press(HidNpadButton_Plus);
    tap(HIT_MENU_ITEM, 1);
    expect(g_app.menu_page == MENU_GROUP_NOTEBOOK, "its group in the + menu");
    tap(HIT_MENU_ITEM, 2);
    expect(g_app.panel == PANEL_CONFIRM, "the trash asks");
    shot("54-confirm-trash-es");
    tap(HIT_CONFIRM_ITEM, 0);
    settle();
    expect(cellOf("Ideas sueltas (copia)") < 0, "trashed");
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
    expect(g_app.tab == TAB_NOTEBOOKS && cellOf("Ideas sueltas (copia)") >= 0, "B: the notebooks, with it");
    g_app.cursor = cellOf("Ideas sueltas (copia)");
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

int main(int argc, char **argv)
{
    g_dir = argc > 1 ? argv[1] : "shots";
    if (!fontInit() || !appInit(&g_app, "home"))
        return 1;
    g_app.sys = (SysInfo){.has_time = true, .hour = 9, .minute = 41, .has_battery = true, .battery_percent = 64};
    libraryScenes();
    canvasTouchScenes();
    canvasPadScenes();
    pagesScenes();
    menuScenes();
    settingsScenes();
    spanishScenes();
    backToLibrary();
    manyNotebooks();
    libraryActions();
    damagedNotebook();
    impatient();
    tvScene();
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
