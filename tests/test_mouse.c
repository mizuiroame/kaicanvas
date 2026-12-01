// SPDX-License-Identifier: AGPL-3.0-or-later
// The Joy-Con mouse: what its samples mean, and what the app does with them, with a simulated source.
#include <string.h>
#include <time.h>

#include "app.h"
#include "buttons.h"
#include "check.h"
#include "cutdisk.h"
#include "mousecore.h"

#define FOLDER TMP_ROOT "/mouse"
#define MS 1000000ull
#define T MOUSE_TRACKED

extern bool g_sim_fails;
extern int g_sim_inits, g_sim_exits;
extern uint32_t g_sim_sides;

static MouseCore g_core;
static MouseSample g_out[MOUSE_SAMPLES];

// A read with one Joy-Con.
static int readOne(uint64_t handle, uint32_t side, const MouseRaw *raw, size_t count, uint64_t now)
{
    mouseCoreBegin(&g_core);
    mouseCoreFeed(&g_core, handle, side, raw, count, now);
    return mouseCoreEnd(&g_core, now, g_out);
}

static void everySampleOnce(void)
{
    const MouseRaw first[2] = {{11, 50, 50, 0, 0, T}, {10, 50, 50, 0, 0, T}};
    const MouseRaw next[4] = {{14, 3, 0, 0, 0, T}, {13, 0, 2, 0, 0, T}, {12, 1, 0, 0, 0, T}, {11, 50, 50, 0, 0, T}};
    mouseCoreReset(&g_core);
    CHECK(readOne(7, MOUSE_RIGHT, first, 2, 0) == 0);  // Just found: no jump.
    CHECK(readOne(7, MOUSE_RIGHT, next, 4, 5 * MS) == 3);
    CHECK(g_out[0].dx == 1 && g_out[1].dy == 2 && g_out[2].dx == 3);  // Oldest first, not summed.
    CHECK(readOne(7, MOUSE_RIGHT, next, 4, 6 * MS) == 0);
}

static void onlyOnTheTable(void)
{
    MouseRaw r = {1, 0, 0, 0, 0, 0};
    mouseCoreReset(&g_core);
    readOne(7, MOUSE_LEFT, &r, 1, 0);
    r = (MouseRaw){2, 90, 90, 5, MOUSE_DRAW, 0};  // In the hand: it moves and clicks.
    CHECK(readOne(7, MOUSE_LEFT, &r, 1, MS) == 0);  // Nothing at all.
    CHECK(mouseCoreSides(&g_core) == 0);
    r = (MouseRaw){3, 4, 0, 0, MOUSE_DRAW, T};  // Put down with the button held: that's not a click.
    CHECK(readOne(7, MOUSE_LEFT, &r, 1, 2 * MS) == 1 && g_out[0].dx == 4 && g_out[0].buttons == 0);
    CHECK(mouseCoreSides(&g_core) == MOUSE_LEFT);
    r = (MouseRaw){4, 0, 0, 0, 0, 0};
    readOne(7, MOUSE_LEFT, &r, 1, 3 * MS);
    r = (MouseRaw){5, 0, 0, 0, MOUSE_DRAW, 0};  // Still on the table, not moving: a click counts.
    CHECK(readOne(7, MOUSE_LEFT, &r, 1, 500 * MS) == 1 && g_out[0].buttons == MOUSE_DRAW);
    r = (MouseRaw){6, 80, 0, 0, MOUSE_DRAW, 0};  // Lifted while pressed: held, and nothing moves.
    CHECK(readOne(7, MOUSE_LEFT, &r, 1, 9000 * MS) == 1 && g_out[0].dx == 0 && g_out[0].buttons == MOUSE_DRAW);
    CHECK(mouseCoreSides(&g_core) == MOUSE_LEFT);  // Its button is the mouse's until it's let go.
    r = (MouseRaw){7, 80, 0, 0, 0, 0};
    CHECK(readOne(7, MOUSE_LEFT, &r, 1, 9001 * MS) == 1 && g_out[0].buttons == 0 && mouseCoreSides(&g_core) == 0);
    r = (MouseRaw){8, 0, 0, 0, MOUSE_DRAW, 0};
    CHECK(readOne(7, MOUSE_LEFT, &r, 1, 9002 * MS) == 1 && g_out[0].buttons == 0);  // In the hand again.
}

static int readBoth(MouseRaw left, MouseRaw right, uint64_t now)
{
    mouseCoreBegin(&g_core);
    mouseCoreFeed(&g_core, 1, MOUSE_LEFT, &left, 1, now);
    mouseCoreFeed(&g_core, 2, MOUSE_RIGHT, &right, 1, now);
    return mouseCoreEnd(&g_core, now, g_out);
}

static void twoJoyCons(void)
{
    mouseCoreReset(&g_core);
    readBoth((MouseRaw){.number = 1}, (MouseRaw){.number = 1}, 0);
    CHECK(readBoth((MouseRaw){2, 0, 0, 0, 0, T}, (MouseRaw){2, 5, 0, 0, 0, T}, MS) == 1 && g_out[0].dx == 5);
    CHECK(readBoth((MouseRaw){3, 6, 0, 0, 0, T}, (MouseRaw){3, 0, 0, 0, 0, T}, 2 * MS) == 1 && g_out[0].dx == 6);
    CHECK(mouseCoreSides(&g_core) == (MOUSE_LEFT | MOUSE_RIGHT));
    CHECK(readBoth((MouseRaw){4, 0, 0, 0, MOUSE_DRAW, T}, (MouseRaw){4, 0, 0, 0, 0, T}, 3 * MS) == 1 &&
          g_out[0].buttons == MOUSE_DRAW);
    // The left one is drawing: the right one moving doesn't take the stroke.
    CHECK(readBoth((MouseRaw){5, 0, 0, 0, MOUSE_DRAW, T}, (MouseRaw){5, 70, 0, 0, 0, T}, 4 * MS) == 1 &&
          g_out[0].dx == 0 && g_out[0].buttons == MOUSE_DRAW);
    // It's taken off while pressed: let go, once.
    mouseCoreBegin(&g_core);
    const MouseRaw right = {6, 0, 0, 0, 0, T};
    mouseCoreFeed(&g_core, 2, MOUSE_RIGHT, &right, 1, 5 * MS);
    CHECK(mouseCoreEnd(&g_core, 5 * MS, g_out) == 1 && g_out[0].buttons == 0);
    mouseCoreBegin(&g_core);
    CHECK(mouseCoreEnd(&g_core, 6 * MS, g_out) == 0 && g_core.count == 0 && mouseCoreSides(&g_core) == 0);
    for (uint64_t h = 10; h < 20; h++)  // More than there can be.
        mouseCoreFeed(&g_core, h, MOUSE_LEFT, &right, 1, 0);
    CHECK(g_core.count == MOUSE_DEVICES);
}

static void clicksAreNotButtons(void)
{
    PadInput pad = {.pressed = HidNpadButton_ZR | HidNpadButton_L | HidNpadButton_A | HidNpadButton_StickRUp,
                    .held = HidNpadButton_R | HidNpadButton_ZL, .lx = 5, .ly = 6, .rx = 7, .ry = 8};
    PadInput r = mousePad(pad, MOUSE_RIGHT), l = mousePad(pad, MOUSE_LEFT), none = mousePad(pad, 0);
    CHECK(r.pressed == (HidNpadButton_L | HidNpadButton_A) && r.held == HidNpadButton_ZL && r.rx == 0 && r.ly == 6);
    CHECK(l.pressed == (HidNpadButton_ZR | HidNpadButton_A | HidNpadButton_StickRUp) && l.held == HidNpadButton_R &&
          l.lx == 0 && l.ry == 8);
    CHECK(!memcmp(&none, &pad, sizeof(pad)));
}

// --- In the app ---

static App g_app;
static uint64_t g_now = 1000000000ull;

static void frame(uint64_t pressed, uint64_t held)
{
    struct timespec t = {0, 1000000};
    nanosleep(&t, NULL);
    g_now += 16666667;
    PadInput pad = {.pressed = pressed, .held = held, .seconds = 1.0f / 60};
    appHandlePad(&g_app, &pad, g_now);
    appUpdate(&g_app, g_now);
}

static void feed(float dx, float dy, uint32_t buttons)
{
    MouseSample s = {dx, dy, 0, buttons};
    g_now += 5 * MS;
    appHandleMouse(&g_app, &s, 1, g_now);
}

static void openNotebook(void)
{
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    for (int i = 0; i < 3000 && !canvasReady(&g_app); i++)
        frame(0, 0);
    CHECK(canvasReady(&g_app));
}

static void onlyWhenAsked(void)
{
    cutClean(FOLDER);
    g_sim_inits = g_sim_exits = 0;
    CHECK(appInit(&g_app, FOLDER) && !g_app.prefs.mouse);
    openNotebook();
    feed(50, 50, MOUSE_DRAW);
    CHECK(g_sim_inits == 0 && pageShown(&g_app.canvas.page) == 0 && g_app.canvas.stroke == STROKE_NONE);
    g_sim_fails = true;  // It can't start: the app is as without it.
    appMouseSet(&g_app, true);
    CHECK(g_sim_inits == 1 && !g_app.prefs.mouse && !g_app.mouse.on);
    g_sim_fails = false;
    appMouseSet(&g_app, true);
    CHECK(g_sim_inits == 2 && g_app.prefs.mouse && g_app.mouse.on);
    appSaveSettings(&g_app);
    CHECK(appFree(&g_app) && g_sim_exits == 1);
    // On from before: not at the start, but with the first notebook; and if that fails, off, and it isn't insisted.
    CHECK(appInit(&g_app, FOLDER) && g_app.prefs.mouse && g_sim_inits == 2);
    for (int i = 0; i < 50; i++)
        frame(0, 0);
    CHECK(g_sim_inits == 2);
    g_sim_fails = true;
    openNotebook();
    frame(0, 0);
    frame(0, 0);
    CHECK(g_sim_inits == 3 && !g_app.prefs.mouse && !g_app.mouse.on);
    g_sim_fails = false;
    appMouseSet(&g_app, true);
}

static void drawsAndTaps(void)
{
    uiHitReset();
    uiHitAdd(76, 44, 1204, 620, HIT_CANVAS, 0);
    uiHitAdd(0, 44, 76, 50, HIT_TOOL, TOOL_ERASER);
    feed(0, 0, MOUSE_DRAW);
    for (int i = 0; i < 20; i++)
        feed(6, 2, MOUSE_DRAW);
    CHECK(g_app.canvas.stroke == STROKE_INK);
    frame(HidNpadButton_Y, 0);  // The pad is left out while it draws.
    CHECK(g_app.canvas.stroke == STROKE_INK);
    feed(0, 0, 0);
    CHECK(g_app.canvas.stroke == STROKE_NONE && pageShown(&g_app.canvas.page) == 1);
    g_sim_sides = MOUSE_RIGHT;  // On the table: ZR is its click, not the pad's.
    frame(HidNpadButton_ZR, HidNpadButton_ZR);
    CHECK(g_app.canvas.stroke == STROKE_NONE);
    frame(HidNpadButton_A, HidNpadButton_A);
    CHECK(g_app.canvas.stroke == STROKE_INK && g_app.canvas.by == DRAW_BY_PAD);
    feed(30, 0, MOUSE_DRAW);  // Not over the pad's stroke.
    feed(0, 0, 0);
    CHECK(g_app.canvas.by == DRAW_BY_PAD);
    frame(0, 0);
    g_sim_sides = 0;
    feed(-5000, -5000, 0);
    feed(10, 60, 0);
    feed(0, 0, MOUSE_DRAW);
    feed(0, 0, 0);
    CHECK(g_app.prefs.tool == TOOL_ERASER && g_app.canvas.stroke == STROKE_NONE);
    canvasSetTool(&g_app, TOOL_PEN);
    // Pressed on the canvas, a panel opens, let go there: the next press works.
    feed(600, 300, 0);
    feed(0, 0, MOUSE_DRAW);
    frame(0, 0);
    appOpenPanel(&g_app, PANEL_TOOLS);
    feed(0, 0, 0);
    g_app.panel = PANEL_NONE;
    feed(0, 0, MOUSE_DRAW);
    CHECK(g_app.canvas.stroke == STROKE_INK);
    int before = pageShown(&g_app.canvas.page);
    appMouseSet(&g_app, false);  // Off in the middle of a stroke: it ends, and the mouse too.
    CHECK(g_app.canvas.stroke == STROKE_NONE && pageShown(&g_app.canvas.page) == before + 1 && !g_app.mouse.on);
    CHECK(g_sim_exits == 2);
    MouseSample wheel = {0, 0, 3, 0};
    appHandleMouse(&g_app, &wheel, 1, g_now);
    CHECK(viewportPercent(&g_app.canvas.view) == 100);
    CHECK(appFree(&g_app) && g_sim_exits == 2);
}

void testMouse(void)
{
    everySampleOnce();
    onlyOnTheTable();
    twoJoyCons();
    clicksAreNotButtons();
    onlyWhenAsked();
    drawsAndTaps();
    inkDrawExit();
}
