// SPDX-License-Identifier: AGPL-3.0-or-later
// The settings' file; and the app without its screens (the preview drives
// them): a card that fails while drawing, and long or odd strokes.
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "app.h"
#include "buttons.h"
#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "languages.h"

#define FOLDER TMP_ROOT "/app"

static App g_app;
static uint64_t g_now = 1000000000ull;

static void settingsFile(void)
{
    Prefs p, q;
    cutClean(FOLDER);
    prefsDefaults(&p);
    CHECK(prefsLoad(&p, FOLDER "/settings.txt"));  // None yet.
    p.smoothing = 4, p.accent = 3, p.toolbar_right = true, p.eraser_width = 7, p.new_paper = PAPER_DOTS;
    snprintf(p.language, sizeof(p.language), "es");
    snprintf(p.background, sizeof(p.background), "mar azul.jpg");
    CHECK(prefsSave(&p, FOLDER "/settings.txt"));
    prefsDefaults(&q);
    CHECK(prefsLoad(&q, FOLDER "/settings.txt") && !memcmp(&p, &q, sizeof(p)));
    static const char BAD[] = "smoothing = 99\naccent = -1\nspeed_width = maybe\nlanguage = ../../etc\nnonsense\n"
                              "clock_24h = 0\nnew_size = 2\n";
    fileReplace(FOLDER "/settings.txt", BAD, sizeof(BAD) - 1);
    prefsDefaults(&q);
    prefsDefaults(&p);
    CHECK(prefsLoad(&q, FOLDER "/settings.txt") && q.smoothing == p.smoothing && q.accent == 0 &&
          !strcmp(q.language, "en") && q.speed_width && !q.clock_24h && q.new_w == INK_PT(612) && q.new_h == INK_PT(792));
    char big[70000];
    memset(big, 'x', sizeof(big));
    fileReplace(FOLDER "/settings.txt", big, sizeof(big));
    CHECK(!prefsLoad(&q, FOLDER "/settings.txt"));
    for (int i = 0; i < TOOL_COUNT; i++) {
        int most = i == TOOL_TEXT ? INK_TEXT_SIZE_MAX : INK_WIDTH_MAX;
        CHECK(toolName((Tool)i)[0] && toolWidth((Tool)i, -5) > 0 && toolWidth((Tool)i, 99) <= most);
        CHECK(toolColor((Tool)i, 3) <= 0xFFFFFF);
    }
}

static void frames(int count)
{
    for (int i = 0; i < count; i++) {
        struct timespec t = {0, 2000000};
        nanosleep(&t, NULL);
        g_now += 16666667;
        PadInput none = {.seconds = 1.0f / 60};
        appHandlePad(&g_app, &none, g_now);
        appUpdate(&g_app, g_now);
    }
}

static bool waitReady(void)
{
    for (int i = 0; i < 2000 && !canvasReady(&g_app); i++)
        frames(1);
    return canvasReady(&g_app);
}

static bool waitState(SaverState state)
{
    for (int i = 0; i < 3000 && saverState() != state; i++)
        frames(1);
    return saverState() == state;
}

static void press(uint64_t button)
{
    PadInput pad = {.pressed = button, .held = button, .seconds = 1.0f / 60};
    g_now += 300000000;
    appHandlePad(&g_app, &pad, g_now);
    frames(1);
}

static void strokeAt(float x, float y)
{
    drawBegin(&g_app, x, y, DRAW_BY_FINGER);
    for (int i = 1; i < 20; i++)
        drawMove(&g_app, x + (float)i * 5, y + (float)(i % 4));
    drawEnd(&g_app);
}

static void start(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(waitReady());
}

// The card fills up: drawing goes on, Back says it isn't saved and stays; with room again, it's saved and leaves.
static void cardFills(void)
{
    start();
    CHECK(waitState(SAVER_ALL_SAVED));
    cutFullAfter(0);
    for (int i = 0; i < 10; i++)
        strokeAt(300, 200 + (float)i * 20);
    CHECK(waitState(SAVER_ERROR));
    press(HidNpadButton_B);
    CHECK(g_app.view == VIEW_CANVAS && pageShown(&g_app.canvas.page) == 10);
    press(HidNpadButton_Y);
    CHECK(pageShown(&g_app.canvas.page) == 9);
    cutFullAfter(-1);
    CHECK(waitState(SAVER_ALL_SAVED));
    press(HidNpadButton_B);
    CHECK(g_app.view == VIEW_LIBRARY);
    frames(200);
    CHECK(g_app.shown_count == 1);
    appLibraryActivate(&g_app, 1);
    CHECK(waitReady() && pageShown(&g_app.canvas.page) == 9 && pageCanRedo(&g_app.canvas.page));
    press(HidNpadButton_X);
    CHECK(pageShown(&g_app.canvas.page) == 10);
    CHECK(appFree(&g_app));
}

static void oddStrokes(void)
{
    start();
    Canvas *c = &g_app.canvas;
    strokeAt(-5000, -5000);
    CHECK(pageShown(&c->page) == 0);  // All of it off the page: nothing kept.
    // One longer than a stroke can be goes on as another, with nothing missing between them.
    drawBegin(&g_app, 200, 200, DRAW_BY_FINGER);
    for (int i = 0; i < 3000; i++)
        drawMove(&g_app, 200 + (float)(i % 2) * 800, 200 + (float)(i % 300));
    drawEnd(&g_app);
    CHECK(pageShown(&c->page) >= 2 && c->page.items[0].count == INK_POINTS_MAX);
    int before = pageShown(&c->page);
    drawBegin(&g_app, 300, 300, DRAW_BY_FINGER);
    drawMove(&g_app, 400, 400);
    drawCancel(&g_app);
    CHECK(pageShown(&c->page) == before);
    // The eraser taken back.
    canvasSetTool(&g_app, TOOL_ERASER);
    drawBegin(&g_app, 600, 250, DRAW_BY_FINGER);
    drawMove(&g_app, 620, 350);
    CHECK(pageShown(&c->page) < before);
    drawCancel(&g_app);
    CHECK(pageShown(&c->page) == before);
    // Hundreds of strokes under one pass of the eraser: more than it looks at in a go.
    canvasSetTool(&g_app, TOOL_PEN);
    canvasClearPage(&g_app);
    for (int i = 0; i < 400; i++)
        strokeAt(300 + (float)(i % 20), 300 + (float)(i / 20));
    CHECK(pageShown(&c->page) == 400);
    canvasSetTool(&g_app, TOOL_ERASER);
    drawBegin(&g_app, 310, 250, DRAW_BY_FINGER);
    drawMove(&g_app, 310, 400);
    drawEnd(&g_app);
    CHECK(pageShown(&c->page) == 0);
    press(HidNpadButton_Y);
    CHECK(pageShown(&c->page) == 400);
    CHECK(waitState(SAVER_ALL_SAVED));
    // A panel opened in the middle of a stroke ends it.
    canvasSetTool(&g_app, TOOL_PEN);
    drawBegin(&g_app, 300, 500, DRAW_BY_PAD);
    drawMove(&g_app, 500, 500);
    press(HidNpadButton_Plus);
    CHECK(g_app.panel == PANEL_MENU && c->stroke == STROKE_NONE && pageShown(&c->page) == 401);
    CHECK(appFree(&g_app));  // Whole, in one go.
    CHECK(cutDoubleOpens() == 0);
}

extern const char *g_preview_typed;

static void tap(float x, float y)
{
    drawBegin(&g_app, x, y, DRAW_BY_FINGER);
    drawEnd(&g_app);
}

// Layout pixels of a page unit.
static float layoutX(float u)
{
    return g_app.canvas.view.x + u * g_app.canvas.view.scale;
}

static float layoutY(float u)
{
    return g_app.canvas.view.y + u * g_app.canvas.view.scale;
}

static const InkItem *onlyText(void)
{
    const Page *p = &g_app.canvas.page;
    const InkItem *found = NULL;
    for (int i = 0; i < p->item_count; i++)
        if (pageShows(&p->items[i]) && p->items[i].kind == INK_TEXT)
            found = found ? NULL : &p->items[i];
    return found;
}

// Written, chosen, edited, moved, restyled, undone, kept; erased by emptying it.
static void textTool(void)
{
    start();
    Canvas *c = &g_app.canvas;
    canvasSetTool(&g_app, TOOL_TEXT);
    tap(500, 300);  // Cancelled keyboard: nothing.
    CHECK(pageShown(&c->page) == 0);
    g_preview_typed = "Hola\r\nmundo\x01";
    tap(500, 300);
    const InkItem *t = onlyText();
    CHECK(t && !strcmp(t->text, "Hola\nmundo") && c->text_id == t->id && t->width == toolWidth(TOOL_TEXT, 2));
    float cx = layoutX((float)(t->box.x0 + t->box.x1) / 2), cy = layoutY((float)(t->box.y0 + t->box.y1) / 2);
    tap(1100, 650);  // Elsewhere, with one chosen: it's let go, nothing new.
    CHECK(c->text_id == 0 && pageShown(&c->page) == 1);
    tap(cx, cy);
    CHECK(c->text_id == onlyText()->id);
    g_preview_typed = "Adiós";
    tap(cx, cy);  // The chosen one again: its words.
    t = onlyText();
    CHECK(t && !strcmp(t->text, "Adiós") && c->page.ops[c->page.op_count - 1].kind == OP_REPLACE);
    int32_t x0 = t->points[0].x;
    drawBegin(&g_app, cx, cy, DRAW_BY_FINGER);
    drawMove(&g_app, cx + 40, cy + 10);
    drawMove(&g_app, cx + 100, cy + 30);
    float dx, dy;
    CHECK(textMoving(&g_app, &dx, &dy) && dx > 0 && pageShown(&c->page) == 0);  // Hidden while it moves.
    drawEnd(&g_app);
    t = onlyText();
    CHECK(t && abs(t->points[0].x - x0 - (int)(100 / c->view.scale)) < 3 && c->text_id == t->id);
    canvasStepColor(&g_app, 1);
    canvasStepWidth(&g_app, 2);
    t = onlyText();
    CHECK(t && t->color == toolColor(TOOL_TEXT, 1) && t->width == toolWidth(TOOL_TEXT, 4));
    press(HidNpadButton_Y);
    press(HidNpadButton_Y);
    t = onlyText();
    CHECK(t && t->color == toolColor(TOOL_TEXT, 0) && t->width == toolWidth(TOOL_TEXT, 2));
    CHECK(waitState(SAVER_ALL_SAVED));
    press(HidNpadButton_B);
    frames(100);
    appLibraryActivate(&g_app, 1);
    CHECK(waitReady() && (t = onlyText()) && !strcmp(t->text, "Adiós"));
    canvasSetTool(&g_app, TOOL_TEXT);
    cx = layoutX((float)(t->box.x0 + t->box.x1) / 2), cy = layoutY((float)(t->box.y0 + t->box.y1) / 2);
    tap(cx, cy);
    g_preview_typed = "";
    tap(cx, cy);  // Emptied: gone.
    CHECK(pageShown(&c->page) == 0 && c->text_id == 0);
    press(HidNpadButton_Y);
    CHECK(pageShown(&c->page) == 1);
    CHECK(appFree(&g_app));
    CHECK(cutDoubleOpens() == 0);
}

void testApp(void)
{
    settingsFile();
    cardFills();
    oddStrokes();
    textTool();
    inkDrawExit();
}
