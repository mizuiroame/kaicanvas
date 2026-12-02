// SPDX-License-Identifier: AGPL-3.0-or-later
// KaiCanvas: notes and drawing for Switch 2 homebrew (kaiHEN + libounce).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <switch.h>

#include "app.h"
#include "approot.h"
#include "buttons.h"
#include "font.h"
#include "gfx.h"
#include "input.h"
#include "inkdraw.h"
#include "lang.h"
#include "pacing.h"
#include "sysinfo.h"
#include "touchring.h"
#include "ui.h"

#define PANEL_W 1920     // In case the touch panel reports its own resolution.
#define TOUCH_STATES 16  // Not the ring's 17: the oldest may be rewritten while it's read.

static char g_folder[APPROOT_PATH_MAX];

static uint64_t nowNs(void)
{
    return armTicksToNs(armGetSystemTick());
}

// One of the panel's states as a sample, in layout pixels.
static void toSample(const HidTouchScreenState *state, float scale, uint64_t time_ns, GestureSample *out)
{
    *out = (GestureSample){.time_ns = time_ns};
    s32 count = state->count < 0 ? 0 : state->count > GESTURE_TOUCHES ? GESTURE_TOUCHES : state->count;
    for (s32 i = 0; i < count; i++) {
        const HidTouchState *t = &state->touches[i];
        out->touches[out->count++] = (GestureTouch){t->finger_id, (float)t->x * scale, (float)t->y * scale};
    }
}

// Every state since the last frame, oldest first. Their times are the frame's: the panel's rate isn't measured yet.
static void readTouch(App *app, uint64_t now)
{
    static HidTouchScreenState states[TOUCH_STATES];
    static SampleRing ring;
    static bool full_hd;  // Seen coordinates beyond 1280x720: scale them down.
    GestureSample samples[TOUCH_STATES];
    uint64_t numbers[TOUCH_STATES];
    size_t n = hidGetTouchScreenStates(states, TOUCH_STATES);
    n = n > TOUCH_STATES ? TOUCH_STATES : n;
    for (size_t i = 0; i < n; i++) {
        numbers[i] = states[i].sampling_number;
        for (s32 k = 0; k < states[i].count && k < GESTURE_TOUCHES; k++)
            full_hd = full_hd || states[i].touches[k].x >= GFX_WIDTH || states[i].touches[k].y >= GFX_HEIGHT;
    }
    size_t fresh = sampleRingNew(&ring, numbers, n);
    float scale = full_hd ? (float)GFX_WIDTH / PANEL_W : 1.0f;
    int count = 0;
    for (size_t i = fresh; i-- > 0;)
        toSample(&states[i], scale, now, &samples[count++]);
    appHandleTouch(app, samples, count, now);
}

static void readPad(App *app, PadState *pad, InputRepeat *repeat, uint64_t now, uint64_t last)
{
    HidAnalogStickState l = padGetStickPos(pad, 0), r = padGetStickPos(pad, 1);
    PadInput input = {
        .pressed = inputRepeatUpdate(repeat, padGetButtonsDown(pad), padGetButtons(pad), now),
        .held = padGetButtons(pad),
        .lx = l.x, .ly = l.y, .rx = r.x, .ry = r.y,
        .seconds = (float)(now - last) / 1e9f,
    };
    appHandlePad(app, &input, now);
}

static void runLoop(App *app)
{
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();
    InputRepeat repeat;
    inputRepeatInit(&repeat, BUTTONS_REPEATING);
    Pacing pacing;
    pacingInit(&pacing);
    uint64_t last = nowNs(), work = 0;
    while (!app->quit && appletMainLoop()) {
        uint64_t wait = pacingWait(&pacing);
        if (wait > 0)
            svcSleepThread((s64)wait);
        padUpdate(&pad);
        uint64_t now = nowNs();
        pacingFrame(&pacing, now - last, work);
        appMeasure(app, (now - last) / 1000, work / 1000);  // The frame before.
        readPad(app, &pad, &repeat, now, last);
        readTouch(app, now);
        MouseSample samples[MOUSE_SAMPLES];
        if (app->mouse.on)
            appHandleMouse(app, samples, mouseRead(samples, now), now);
        last = now;
        appUpdate(app, now);
        sysinfoGet(&app->sys, now);
        gfxBegin();
        uiDraw(app, now);
        work = nowNs() - now;
        gfxEnd();
    }
}

// Shows a message on libnx's text console until + is pressed, and writes it to error.txt in KaiCanvas' folder.
static void showError(const char *message)
{
    char path[APPROOT_PATH_MAX + 16];
    snprintf(path, sizeof(path), "%s/error.txt", g_folder);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "%s\n", message);
        fclose(f);
    }
    consoleInit(NULL);
    printf("\n  %s\n\n  Press + to exit.\n", message);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
}

int main(int argc, char **argv)
{
    appRootFolder(argc > 0 ? argv[0] : NULL, "kaicanvas", g_folder, sizeof(g_folder));
    appRootMakeFolder(g_folder);
    srand((unsigned)time(NULL) ^ (unsigned)armGetSystemTick());
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    // With one Joy-Con out as a mouse, the one still attached works too (hbmenu asks for the same).
    hidSetNpadHandheldActivationMode(HidNpadHandheldActivationMode_Single);
    if (!gfxInit()) {
        showError("KaiCanvas could not start drawing (the GPU or its window).");
        return 1;
    }
    if (!fontInit()) {
        gfxExit();
        showError("KaiCanvas could not load its fonts.");
        return 1;
    }
    sysinfoInit();
    static App app;
    bool started = strlen(g_folder) < APP_FOLDER_MAX && appInit(&app, g_folder);
    bool saved = true;
    if (started) {
        // After everything else is up: the network starts only through netInit, on the check's own call.
        appStartUpdates(&app, argc > 0 ? argv[0] : NULL);
        if (!inkDrawInit())
            appNotice(&app, NOTICE_ERROR, T("The GPU refused what the ink needs: pages won't show their strokes."));
        runLoop(&app);
        appStopUpdates();  // Its download cancelled, its thread joined.
        saved = appFree(&app);
    }
    inkDrawExit();
    sysinfoExit();
    fontExit();
    gfxExit();
    if (!started)
        showError("KaiCanvas could not start (its folder, or a thread).");
    else if (!saved)
        showError("Some strokes could not be saved: the SD card is full or failed.");
    return 0;
}
