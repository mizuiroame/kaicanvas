// SPDX-License-Identifier: AGPL-3.0-or-later
// Step 2: the Joy-Con 2 as a mouse. The same Nmouse calls that libounce's own
// PadPointer makes (pad_pointer.c): Initialize, GetHandles for player 1 and
// Handheld, GetTypeSet, GetStatesWithDelta, Finalize. No setting is changed.
#include <string.h>

#include "inputtest.h"
#include "series.h"
#include "touchring.h"

#define STATES 16
#define SIDES 2  // Left, right.
#define PHASES 3
#define FLAG_VALUES 8
#define AREA_W 1280
#define AREA_H 720
#define FLAG_TRACKED BIT(1)

typedef struct {
    SampleRing ring;
    Series delta;                  // delta_time of each sample, ns.
    u64 samples, tracked;          // tracked: those with FLAG_TRACKED.
    u32 flag_values[FLAG_VALUES];  // Different values of flags seen, and how many times each.
    u64 flag_counts[FLAG_VALUES];
    int flag_count;
    u32 buttons;
    s32 max_move, wheel_min, wheel_max;
    bool seen;
} SideResult;

typedef struct {
    SideResult sides[SIDES];
    Result last_error;
    int most_handles;
    double start;
} MouseResult;

static void addFlags(SideResult *s, u32 flags)
{
    for (int i = 0; i < s->flag_count; i++) {
        if (s->flag_values[i] == flags) {
            s->flag_counts[i]++;
            return;
        }
    }
    if (s->flag_count < FLAG_VALUES) {
        s->flag_values[s->flag_count] = flags;
        s->flag_counts[s->flag_count++] = 1;
    }
}

static void addSample(SideResult *s, const HidNmouseStateWithDelta *state)
{
    s->samples++;
    seriesAdd(&s->delta, state->delta_time);
    addFlags(s, state->flags);
    if (state->flags & FLAG_TRACKED)
        s->tracked++;
    s->buttons |= state->buttons;
    s64 dx = state->delta_x, dy = state->delta_y;
    dx = dx < 0 ? -dx : dx, dy = dy < 0 ? -dy : dy;
    s64 move = dx > dy ? dx : dy;
    s->max_move = move > s->max_move ? (s32)move : s->max_move;
    s->wheel_min = state->wheel_delta_y < s->wheel_min ? state->wheel_delta_y : s->wheel_min;
    s->wheel_max = state->wheel_delta_y > s->wheel_max ? state->wheel_delta_y : s->wheel_max;
}

static void readDevice(MouseResult *m, HidNmouseHandle handle)
{
    u32 types = 0;
    Result rc = hidGetNmouseTypeSet(handle, &types);
    int side = types & HidNmouseType_JoyLeft ? 0 : types & HidNmouseType_JoyRight ? 1 : -1;
    if (R_FAILED(rc))
        m->last_error = rc;
    if (R_FAILED(rc) || side < 0)
        return;
    SideResult *s = &m->sides[side];
    s->seen = true;
    HidNmouseStateWithDelta states[STATES];
    size_t total = 0;
    rc = hidGetNmouseStatesWithDelta(handle, states, STATES, &total);
    if (R_FAILED(rc)) {
        m->last_error = rc;
        return;
    }
    total = total > STATES ? STATES : total;
    u64 numbers[STATES];
    for (size_t i = 0; i < total; i++)
        numbers[i] = states[i].sampling_number;
    for (size_t i = sampleRingNew(&s->ring, numbers, total); i-- > 0;)
        addSample(s, &states[i]);
}

static void readMice(MouseResult *m)
{
    static const HidNpadIdType IDS[2] = {HidNpadIdType_No1, HidNpadIdType_Handheld};
    int found_all = 0;
    for (int i = 0; i < 2; i++) {
        HidNmouseHandle handles[HID_NMOUSE_HANDLES_PER_NPAD];
        s32 found = 0;
        if (R_FAILED(hidGetNmouseHandles(handles, HID_NMOUSE_HANDLES_PER_NPAD, IDS[i], &found)))
            continue;
        for (s32 k = 0; k < found && k < HID_NMOUSE_HANDLES_PER_NPAD; k++, found_all++)
            readDevice(m, handles[k]);
    }
    m->most_handles = found_all > m->most_handles ? found_all : m->most_handles;
}

static void drawLive(const MouseResult *m)
{
    goToLine(8);
    say("  Seconds %.1f    Joy-Con mice found: %d    last error 0x%x\n", nowSeconds() - m->start, m->most_handles,
        m->last_error);
    for (int i = 0; i < SIDES; i++) {
        const SideResult *s = &m->sides[i];
        say("  %-5s samples %llu  tracking %llu  buttons seen 0x%x  wheel %d to %d\n", i ? "RIGHT" : "LEFT",
            (unsigned long long)s->samples, (unsigned long long)s->tracked, s->buttons, s->wheel_min, s->wheel_max);
    }
    say("\n  A: done with this one, next     B: stop the step\n");
}

static void writeSide(SideResult *s, const char *name, double seconds)
{
    report("  %s: samples %llu (%.1f per second), lost %llu, tracking (bit 1) %llu, buttons 0x%x\n", name,
           (unsigned long long)s->samples, seconds > 0 ? (double)s->samples / seconds : 0.0,
           (unsigned long long)s->ring.lost, (unsigned long long)s->tracked, s->buttons);
    report("    delta_time ns: min %llu avg %llu p95 %llu max %llu; largest move %d; wheel %d to %d\n",
           (unsigned long long)s->delta.min, (unsigned long long)seriesAverage(&s->delta),
           (unsigned long long)seriesPercentile(&s->delta, 95), (unsigned long long)s->delta.max, s->max_move,
           s->wheel_min, s->wheel_max);
    for (int k = 0; k < s->flag_count; k++)
        report("    flags 0x%x: %llu\n", s->flag_values[k], (unsigned long long)s->flag_counts[k]);
}

static void writeResult(MouseResult *m, const char *name)
{
    double seconds = nowSeconds() - m->start;
    report("\n[2 mouse: %s]  %.1f s, mice found %d, last error 0x%x\n", name, seconds, m->most_handles, m->last_error);
    for (int i = 0; i < SIDES; i++) {
        if (m->sides[i].seen)
            writeSide(&m->sides[i], i ? "right" : "left", seconds);
    }
}

static Key measure(const char *name, const char *what)
{
    MouseResult m;
    memset(&m, 0, sizeof(m));
    bool ok = true;
    for (int i = 0; i < SIDES; i++)
        ok = seriesInit(&m.sides[i].delta) && ok;
    m.start = nowSeconds();
    clearScreen(name);
    say("  %s\n", ok ? what : "Not enough memory.");
    Key key = ok ? KEY_NONE : KEY_B;
    for (unsigned frame = 0; key == KEY_NONE; frame++) {
        readMice(&m);
        if (frame % 6 == 0)
            drawLive(&m);
        key = nextFrame();
    }
    goToLine(14);
    if (ok)
        writeResult(&m, name);
    for (int i = 0; i < SIDES; i++)
        seriesFree(&m.sides[i].delta);
    return key;
}

static Key measureAll(void)
{
    static const char *const NAMES[PHASES] = {"on the table", "in the hand", "buttons"};
    static const char *const ASKS[PHASES] = {
        "Slide each Joy-Con on the table, on its side, for 10 seconds.",
        "Hold both Joy-Con in the air, still, then move them, for 10 seconds.",
        "On the table: press L, ZL, R, ZR and move both sticks, one at a time.",
    };
    Key key = KEY_A;
    for (int i = 0; i < PHASES && key == KEY_A; i++)
        key = measure(NAMES[i], ASKS[i]);
    return key;
}

Key mouseStep(void)
{
    static const char *const WHAT[] = {
        "This step calls hidInitializeNmouse(NULL, 0, 1280, 720, Default), then every frame",
        "hidGetNmouseHandles (player 1 and Handheld), hidGetNmouseTypeSet and",
        "hidGetNmouseStatesWithDelta; hidFinalizeNmouse at the end.",
        "They are the calls of libounce's PadPointer, which ScummVM for Switch 2 uses.",
        "No Kai app has called them before. Risk: low, not zero. If the system closed,",
        "the console would have to be restarted and the FS exploit run again.",
    };
    Key key = confirmStep("2. Joy-Con 2 as a mouse", WHAT, 6);
    if (key != KEY_A)
        return key;
    Result rc = hidInitializeNmouse(NULL, 0, AREA_W, AREA_H, HidNmousePointerType_Default);
    if (R_FAILED(rc)) {
        report("\n[2 mouse] hidInitializeNmouse failed: 0x%x\n", rc);
        return waitForBack();
    }
    key = measureAll();
    report("  hidFinalizeNmouse: 0x%x\n", hidFinalizeNmouse());
    return key == KEY_EXIT ? key : waitForBack();
}
