// SPDX-License-Identifier: AGPL-3.0-or-later
// The mouse over the screens: it draws on the canvas, taps the controls, and its wheel zooms or scrolls.
#include <math.h>

#include "app.h"
#include "gfx.h"
#include "lang.h"

#define WHEEL_ZOOM 2.2f        // Times per second, while it turns: how big its numbers are isn't known.
#define WHEEL_SCROLL 900.0f    // The library's, pixels per second.
#define MAX_STEP 0.05f

// Turned on in Settings, or at the first notebook opened with the setting on: never just by starting the app.
bool appMouseStart(App *app)
{
    AppMouse *m = &app->mouse;
    if (m->on)
        return true;
    m->tried = true;
    m->on = mouseInit();
    m->x = GFX_WIDTH / 2.0f;
    m->y = GFX_HEIGHT / 2.0f;
    m->buttons = 0;
    m->last_ns = app->now_ns;
    if (!m->on)
        appNotice(app, NOTICE_ERROR, T("The Joy-Con mouse couldn't start: it stays off."));
    return m->on;
}

void appMouseStop(App *app)
{
    AppMouse *m = &app->mouse;
    if (!m->on)
        return;
    if (app->canvas.stroke != STROKE_NONE && app->canvas.by == DRAW_BY_MOUSE)
        drawEnd(app);
    mouseExit();
    m->on = m->shown = false;
    m->buttons = 0;
}

void appMouseSet(App *app, bool on)
{
    if (!on)
        appMouseStop(app);
    app->prefs.mouse = on && appMouseStart(app);
}

void appMouseUpdate(App *app)
{
    if (!app->prefs.mouse || app->mouse.on || app->mouse.tried || !canvasReady(app))
        return;
    if (!appMouseStart(app)) {
        app->prefs.mouse = false;
        appSaveSettings(app);
    }
}

static bool drawingNow(const App *app)
{
    return app->canvas.stroke != STROKE_NONE && app->canvas.by == DRAW_BY_MOUSE;
}

static void pressedAt(App *app, float x, float y)
{
    const HitRegion *r = uiHitFind((int)x, (int)y);
    if (r && r->kind == HIT_CANVAS && app->view == VIEW_CANVAS && app->panel == PANEL_NONE) {
        if (app->canvas.stroke == STROKE_NONE)  // Not over a finger's.
            drawBegin(app, x, y, DRAW_BY_MOUSE);
    } else if (r) {
        HitRegion copy = *r;
        appTapped(app, &copy);
    }
}

static void turnWheel(App *app, float wheel, float seconds)
{
    if (wheel == 0 || app->panel != PANEL_NONE)
        return;
    float up = wheel > 0 ? 1.0f : -1.0f;
    if (app->view == VIEW_CANVAS)
        canvasZoom(app, powf(WHEEL_ZOOM, up * seconds), app->mouse.x, app->mouse.y);
    else
        appLibraryScroll(app, (int)lroundf(-up * WHEEL_SCROLL * seconds));
}

static void move(AppMouse *m, float dx, float dy)
{
    m->x = fminf(fmaxf(m->x + dx, 0), GFX_WIDTH - 1);
    m->y = fminf(fmaxf(m->y + dy, 0), GFX_HEIGHT - 1);
}

void appHandleMouse(App *app, const MouseSample *samples, int count, uint64_t now_ns)
{
    static const float SPEEDS[PREFS_SPEED_STEPS] = {0.4f, 0.7f, 1.0f, 1.5f, 2.2f};
    AppMouse *m = &app->mouse;
    if (!m->on)
        return;
    app->now_ns = now_ns;
    float seconds = fminf((float)(now_ns - m->last_ns) / 1e9f, MAX_STEP), wheel = 0;
    m->last_ns = now_ns;
    for (int i = 0; i < count && m->on; i++) {  // A tap may turn it off.
        const MouseSample *s = &samples[i];
        uint32_t pressed = s->buttons & ~m->buttons, released = m->buttons & ~s->buttons;
        m->buttons = s->buttons;
        if (s->dx != 0 || s->dy != 0 || pressed) {
            m->shown = true;
            app->canvas.cursor_shown = false;
        }
        move(m, s->dx * SPEEDS[app->prefs.mouse_speed], s->dy * SPEEDS[app->prefs.mouse_speed]);
        if (pressed & MOUSE_DRAW)
            pressedAt(app, m->x, m->y);
        else if (drawingNow(app))
            drawMove(app, m->x, m->y);
        if ((released & MOUSE_DRAW) && drawingNow(app))
            drawEnd(app);
        wheel += s->wheel;
    }
    if (m->on)
        turnWheel(app, wheel, seconds);
}
