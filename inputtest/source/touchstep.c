// SPDX-License-Identifier: AGPL-3.0-or-later
// Step 1: what the touch panel gives. Calls hidInitializeTouchScreen once and
// hidGetTouchScreenStates each frame, as KaiPlayer and its siblings do; here
// asking for 16 states instead of 1 (both only read the shared memory).
#include <string.h>

#include "inputtest.h"
#include "series.h"
#include "touchring.h"

#define STATES 16
#define PHASES 3
#define SERIES_COUNT 5
#define FRAME_SECONDS (1.0 / 60.0)

enum { S_DELTA, S_GAP, S_PER_FRAME, S_DIAMETER_X, S_DIAMETER_Y };

typedef struct {
    SampleRing ring;
    Series series[SERIES_COUNT];
    u64 touches, states;
    u32 max_x, max_y, max_angle, max_finger_id, attributes;
    s32 max_count;
    double start, touched;
} TouchResult;

static bool resultInit(TouchResult *t)
{
    memset(t, 0, sizeof(*t));
    bool ok = true;
    for (int i = 0; i < SERIES_COUNT; i++)
        ok = seriesInit(&t->series[i]) && ok;
    t->start = nowSeconds();
    return ok;
}

static void resultFree(TouchResult *t)
{
    for (int i = 0; i < SERIES_COUNT; i++)
        seriesFree(&t->series[i]);
}

static void keepMost(u32 *most, u32 v)
{
    if (v > *most)
        *most = v;
}

static void addTouch(TouchResult *t, const HidTouchState *s)
{
    t->touches++;
    seriesAdd(&t->series[S_DELTA], s->delta_time);
    seriesAdd(&t->series[S_DIAMETER_X], s->diameter_x);
    seriesAdd(&t->series[S_DIAMETER_Y], s->diameter_y);
    keepMost(&t->max_x, s->x);
    keepMost(&t->max_y, s->y);
    keepMost(&t->max_angle, s->rotation_angle);
    keepMost(&t->max_finger_id, s->finger_id);
    t->attributes |= s->attributes;
}

static void readPanel(TouchResult *t)
{
    static HidTouchScreenState states[STATES];
    size_t n = hidGetTouchScreenStates(states, STATES);
    n = n > STATES ? STATES : n;
    u64 numbers[STATES];
    for (size_t i = 0; i < n; i++)
        numbers[i] = states[i].sampling_number;
    size_t fresh = sampleRingNew(&t->ring, numbers, n);
    bool touching = false;
    for (size_t i = fresh; i-- > 0;) {
        const HidTouchScreenState *s = &states[i];
        if (i + 1 < fresh)
            seriesAdd(&t->series[S_GAP], s->sampling_number - states[i + 1].sampling_number);
        t->states++;
        s32 count = s->count < 0 ? 0 : s->count > 16 ? 16 : s->count;
        t->max_count = count > t->max_count ? count : t->max_count;
        for (s32 k = 0; k < count; k++)
            addTouch(t, &s->touches[k]);
        touching = touching || count > 0;
    }
    if (touching) {
        seriesAdd(&t->series[S_PER_FRAME], fresh);
        t->touched += FRAME_SECONDS;
    }
}

static void drawLive(const TouchResult *t)
{
    goToLine(8);
    const Series *dx = &t->series[S_DIAMETER_X], *dy = &t->series[S_DIAMETER_Y];
    say("  Seconds %.1f   panel states %llu   touches read %llu\n", nowSeconds() - t->start,
        (unsigned long long)t->states, (unsigned long long)t->touches);
    say("  Fingers at once, most: %d     x up to %u, y up to %u\n", t->max_count, t->max_x, t->max_y);
    say("  Diameter x %llu-%llu   y %llu-%llu   angle up to %u\n", (unsigned long long)dx->min,
        (unsigned long long)dx->max, (unsigned long long)dy->min, (unsigned long long)dy->max, t->max_angle);
    say("  States per frame, most: %llu   lost: %llu\n", (unsigned long long)t->series[S_PER_FRAME].max,
        (unsigned long long)t->ring.lost);
    say("\n  A: done with this one, next     B: stop the step\n");
}

static void writeResult(TouchResult *t, const char *name)
{
    static const char *const NAMES[SERIES_COUNT] = {"delta_time (ns)", "sampling_number gap", "new states per frame",
                                                    "diameter_x", "diameter_y"};
    double seconds = nowSeconds() - t->start;
    report("\n[1 touch: %s]  %.1f s, about %.1f s touching\n", name, seconds, t->touched);
    report("  states %llu (%.1f per second), touches %llu, lost %llu\n", (unsigned long long)t->states,
           seconds > 0 ? (double)t->states / seconds : 0.0, (unsigned long long)t->touches,
           (unsigned long long)t->ring.lost);
    report("  fingers at once %d, finger id up to %u, attributes seen 0x%x\n", t->max_count, t->max_finger_id,
           t->attributes);
    report("  x up to %u, y up to %u, angle up to %u\n", t->max_x, t->max_y, t->max_angle);
    for (int i = 0; i < SERIES_COUNT; i++) {
        Series *s = &t->series[i];
        report("  %-22s n %llu  min %llu  avg %llu  p95 %llu  max %llu\n", NAMES[i], (unsigned long long)s->seen,
               (unsigned long long)s->min, (unsigned long long)seriesAverage(s),
               (unsigned long long)seriesPercentile(s, 95), (unsigned long long)s->max);
    }
}

// One of finger, stylus, palm: until A (next) or B or + (stop).
static Key measure(const char *name, const char *what)
{
    TouchResult t;
    if (!resultInit(&t)) {
        resultFree(&t);
        say("  Not enough memory.\n");
        return KEY_B;
    }
    clearScreen(name);
    say("  %s\n", what);
    Key key = KEY_NONE;
    for (unsigned frame = 0; key == KEY_NONE; frame++) {
        readPanel(&t);
        if (frame % 6 == 0)
            drawLive(&t);
        key = nextFrame();
    }
    goToLine(16);
    writeResult(&t, name);
    resultFree(&t);
    return key;
}

Key touchStep(void)
{
    static const char *const WHAT[] = {
        "This step calls hidInitializeTouchScreen() once, then reads the touch panel",
        "every frame with hidGetTouchScreenStates(16). KaiPlayer and its siblings make",
        "the same calls (asking for 1 state). It changes no setting of the panel.",
        "Risk: low. There's nothing here the other Kai apps don't call.",
    };
    static const char *const NAMES[PHASES] = {"finger", "stylus", "palm"};
    static const char *const ASKS[PHASES] = {
        "Draw fast circles with ONE FINGER for 10 seconds, also along the edges.\n  Then put as many fingers as you can.",
        "Draw fast circles with the STYLUS for 10 seconds (no stylus: press A at once).",
        "Rest your PALM as when writing, for 5 seconds, then palm and finger together.",
    };
    Key key = confirmStep("1. touch", WHAT, 4);
    if (key != KEY_A)
        return key;
    hidInitializeTouchScreen();
    for (int i = 0; i < PHASES && key == KEY_A; i++)
        key = measure(NAMES[i], ASKS[i]);
    return key == KEY_EXIT ? key : waitForBack();
}
