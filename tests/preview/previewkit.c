// SPDX-License-Identifier: AGPL-3.0-or-later
#include "previewkit.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "buttons.h"
#include "fitcheck.h"
#include "font.h"
#include "lang.h"

static uint32_t g_pixels[GFX_FB_WIDTH * GFX_FB_HEIGHT];
static char g_fit_scratch[FIT_NOTES_MAX][FIT_TEXT_MAX];
int g_problems, g_expected;
const char *g_dir;
uint64_t g_now = 1000000000ull;
App g_app;

void expectAt(int line, bool ok, const char *what)
{
    g_expected++;
    if (!ok) {
        printf("PREVIEW: line %d: %s\n", line, what);
        g_problems++;
    }
}

// --- Pictures and targets ---

void writePpm(const char *name)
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

void draw(void)
{
    gfxSetTarget(g_pixels, GFX_FB_WIDTH);
    uiDraw(&g_app, g_now);
    gfxSetTarget(NULL, 0);
}

bool isBackground(const HitRegion *r)
{
    return r->kind == HIT_LIST || r->kind == HIT_OVERLAY_OUT || r->kind == HIT_CANVAS ||
           ((r->kind == HIT_MENU_ITEM || r->kind == HIT_ROW || r->kind == HIT_PICK) && r->arg < 0);
}

// A stepped row's arrows are drawn at both sides of its value: a tap on each must step that way.
static void checkArrows(const char *name)
{
    PanelRow rows[PANEL_ROWS_MAX];
    bool on = g_app.panel == PANEL_SETTINGS || g_app.panel == PANEL_OPTIONS || g_app.panel == PANEL_NEW || g_app.panel == PANEL_TOOLS;
    int n = on ? appPanelRows(&g_app, rows) : 0;
    for (int i = 0; i < n; i++) {
        const HitRegion *plus = rows[i].kind == ROW_STEP ? targetOf(HIT_ROW_STEP, i * 2 + 1) : NULL;
        if (!plus)
            continue;
        const char *shown = rows[i].value_is_name ? T(rows[i].value) : rows[i].value;
        int right = plus->x + plus->w - 20, y = plus->y + plus->h / 2;
        const HitRegion *less = uiHitFind(right - 37 - fontTextWidth(FONT_BOLD, 20, shown), y);
        const HitRegion *more = uiHitFind(right - 5, y);
        bool less_ok = less && less->kind == HIT_ROW_STEP && less->arg == i * 2;
        bool more_ok = more && more->kind == HIT_ROW_STEP && more->arg == i * 2 + 1;
        if (!less_ok || !more_ok) {
            printf("ARROWS: %s: row %d steps the wrong way\n", name, i);
            g_problems++;
        }
    }
}

// Every target's middle must find that target (not one drawn over it). The ones under an open panel don't count.
void checkTouch(const char *name)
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
    checkArrows(name);
}

// User data may be cut with an ellipsis: paths, notebooks' titles, pictures' names. A translation may not.
static bool mayBeCut(const char *text)
{
    if (strchr(text, '/') || !strcmp(text, g_app.canvas.info.title))
        return true;
    for (int i = 0; i < g_app.book_count; i++)
        if (!strcmp(text, g_app.books[i].entry.title) || !strcmp(text, g_app.books[i].entry.name))
            return true;
    for (int i = 0; i < g_app.pick_count; i++)
        if (!strcmp(text, g_app.pick_names[i]))
            return true;
    return !strcmp(text, g_app.confirm_text) && strchr(text, '"');  // A question about a notebook, by its title.
}

static void checkFit(const char *name)
{
    char notes[FIT_NOTES_MAX][FIT_TEXT_MAX];
    int n = fitTake(notes);
    for (int i = 0; i < n; i++) {
        if (mayBeCut(notes[i])) {
            if (getenv("KAICANVAS_FIT_ALL"))  // Those allowed too, to see the check at work.
                printf("FIT: %s (%s): cut, as it may be: %s\n", name, langName(), notes[i]);
            continue;
        }
        if (!fontCanDraw(FONT_REGULAR, notes[i])) {  // No font for its letters here (Japanese without one): boxes.
            printf("FIT: %s (%s): can't be measured without its font: %s\n", name, langName(), notes[i]);
            continue;
        }
        printf("FIT: %s (%s): doesn't fit: %s\n", name, langName(), notes[i]);
        g_problems++;
    }
}

static void shotOf(const char *name, bool keep_notices)
{
    if (!keep_notices)
        g_app.notices = (Notices){0};
    else
        g_now += 2 * NOTICE_SLIDE_NS;  // The newest has slid in.
    fitTake((char (*)[FIT_TEXT_MAX])g_fit_scratch);
    draw();
    for (int i = 0; i < 100 && g_app.view == VIEW_CANVAS && g_app.canvas.tiles.missing > 0; i++)  // Until every tile is made.
        draw();
    checkTouch(name);
    checkFit(name);
    writePpm(name);
    if (getenv("KAICANVAS_TIMES")) {  // How long each scene takes, to find a slow one.
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        fprintf(stderr, "%ld.%03ld %s\n",(long)t.tv_sec, t.tv_nsec / 1000000, name);
    }
}

void shot(const char *name)
{
    shotOf(name, false);
}

void shotWithNotices(const char *name)
{
    shotOf(name, true);
}

// --- Buttons, sticks and fingers ---

void frame(const PadInput *pad)
{
    g_now += FRAME_NS;
    appHandlePad(&g_app, pad, g_now);
    appUpdate(&g_app, g_now);
}

void press(uint64_t buttons)
{
    g_now += STEP_NS;
    PadInput pad = {.pressed = buttons, .held = buttons, .seconds = 1.0f / 60};
    frame(&pad);
    PadInput none = {.seconds = 1.0f / 60};
    frame(&none);
    draw();  // The touch targets of what's now on screen.
}

void touchAt(int count, float x1, float y1, float x2, float y2)
{
    g_now += 4000000;
    GestureSample s = {.count = count, .time_ns = g_now, .touches = {{1, x1, y1}, {2, x2, y2}}};
    appHandleTouch(&g_app, &s, 1, g_now);
}

void liftFinger(void)
{
    touchAt(0, 0, 0, 0, 0);
    appUpdate(&g_app, g_now);
    g_now += STEP_NS;
    draw();
}

const HitRegion *targetOf(HitKind kind, int arg)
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
void tapAt(int line, HitKind kind, int arg)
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

void fingerStroke(float x0, float y0, float x1, float y1, float bend)
{
    for (int i = 0; i <= 60; i++) {
        float t = (float)i / 60;
        touchAt(1, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t + bend * sinf(t * 6.2832f), 0, 0);
    }
    liftFinger();
}

// Waits for the saver, as frames go by.
bool settledNow(void)
{
    return !g_app.listing && !g_app.canvas.opening && !g_app.canvas.loading && saverState() == SAVER_ALL_SAVED;
}

void settle(void)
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

int shownNow(void)
{
    return pageShown(&g_app.canvas.page);
}

void newNotebook(const char *title)
{
    press(HidNpadButton_Y);
    expect(g_app.panel == PANEL_NEW, "Y opens New notebook");
    g_app.rows_cursor = 0;
    g_preview_typed = title;
    press(HidNpadButton_A);
    expect(!strcmp(g_app.new_title, title), "A on the title types it");
    g_app.rows_cursor = panelRow("Create");
    press(HidNpadButton_A);
    settle();
    expect(g_app.view == VIEW_CANVAS && canvasReady(&g_app), "Create opens the canvas");
    draw();
}

int panelRow(const char *label)
{
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows);
    for (int i = 0; i < n; i++)
        if (!strcmp(rows[i].label, label))
            return i;
    return -1;
}
