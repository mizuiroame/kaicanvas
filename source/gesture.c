// SPDX-License-Identifier: AGPL-3.0-or-later
#include "gesture.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define PINCH_MIN_DISTANCE 20.0f  // Closer fingers would jump in zoom.

void gestureReset(Gesture *g)
{
    memset(g, 0, sizeof(*g));
}

static const GestureTouch *find(const GestureSample *s, uint32_t id)
{
    for (int i = 0; i < s->count && i < GESTURE_TOUCHES; i++)
        if (s->touches[i].id == id)
            return &s->touches[i];
    return NULL;
}

static const GestureTouch *other(const GestureSample *s, uint32_t id)
{
    for (int i = 0; i < s->count && i < GESTURE_TOUCHES; i++)
        if (s->touches[i].id != id)
            return &s->touches[i];
    return NULL;
}

static float distance(const GestureTouch *a, const GestureTouch *b)
{
    return fmaxf(hypotf(a->x - b->x, a->y - b->y), PINCH_MIN_DISTANCE);
}

static void beginTwo(Gesture *g, const GestureTouch *a, const GestureTouch *b)
{
    g->state = GESTURE_TWO;
    g->first = a->id;
    g->second = b->id;
    g->last_x = (a->x + b->x) / 2;
    g->last_y = (a->y + b->y) / 2;
    g->last_distance = distance(a, b);
}

static GestureEvent fromIdle(Gesture *g, const GestureOptions *options, const GestureSample *s)
{
    if (s->count >= 2) {  // Both came in the same sample.
        beginTwo(g, &s->touches[0], &s->touches[1]);
        return (GestureEvent){GESTURE_NONE};
    }
    const GestureTouch *t = &s->touches[0];
    g->first = t->id;
    g->start_x = g->last_x = t->x;
    g->start_y = g->last_y = t->y;
    g->start_ns = s->time_ns;
    g->moved = false;
    if (options->finger_pans) {
        g->state = GESTURE_ONE_PANS;
        return (GestureEvent){GESTURE_NONE};
    }
    if (options->hand_top > 0 && t->y >= options->hand_top) {  // The hand: the finger that draws may still come.
        return (GestureEvent){GESTURE_NONE};
    }
    g->state = GESTURE_DRAWING;
    return (GestureEvent){GESTURE_BEGIN, t->x, t->y, 0, 0, 1};
}

// A sample without the hand's touches (those below hand_top), while nothing is followed yet.
static GestureSample withoutHand(const GestureOptions *options, const GestureSample *s)
{
    GestureSample out = {.time_ns = s->time_ns};
    for (int i = 0; i < s->count && i < GESTURE_TOUCHES; i++)
        if (options->hand_top <= 0 || s->touches[i].y < options->hand_top)
            out.touches[out.count++] = s->touches[i];
    return out;
}

static GestureEvent drawing(Gesture *g, const GestureOptions *options, const GestureSample *s)
{
    const GestureTouch *t = find(s, g->first);
    if (!t) {
        g->state = s->count ? GESTURE_WAITING : GESTURE_IDLE;
        return (GestureEvent){GESTURE_END, g->last_x, g->last_y, 0, 0, 1};
    }
    const GestureTouch *second = other(s, g->first);
    bool hand = second && options->hand_top > 0 && second->y >= options->hand_top;
    g->moved = g->moved || hypotf(t->x - g->start_x, t->y - g->start_y) >= GESTURE_SECOND_PX;
    if (second && !hand && !g->moved && s->time_ns - g->start_ns <= GESTURE_SECOND_NS) {
        beginTwo(g, t, second);
        return (GestureEvent){GESTURE_CANCEL, t->x, t->y, 0, 0, 1};
    }
    if (t->x == g->last_x && t->y == g->last_y)
        return (GestureEvent){GESTURE_NONE};
    g->last_x = t->x;
    g->last_y = t->y;
    return (GestureEvent){GESTURE_MOVE, t->x, t->y, 0, 0, 1};
}

static GestureEvent onePans(Gesture *g, const GestureSample *s)
{
    const GestureTouch *t = find(s, g->first);
    if (!t) {
        g->state = s->count ? GESTURE_WAITING : GESTURE_IDLE;
        return (GestureEvent){GESTURE_NONE};
    }
    const GestureTouch *second = other(s, g->first);
    if (second) {
        beginTwo(g, t, second);
        return (GestureEvent){GESTURE_NONE};
    }
    GestureEvent e = {GESTURE_PAN, t->x, t->y, t->x - g->last_x, t->y - g->last_y, 1};
    g->last_x = t->x;
    g->last_y = t->y;
    return e;
}

static GestureEvent twoFingers(Gesture *g, const GestureSample *s)
{
    const GestureTouch *a = find(s, g->first), *b = find(s, g->second);
    if (!a || !b) {  // One was lifted: nothing more until all are.
        g->state = s->count ? GESTURE_WAITING : GESTURE_IDLE;
        return (GestureEvent){GESTURE_NONE};
    }
    float x = (a->x + b->x) / 2, y = (a->y + b->y) / 2, d = distance(a, b);
    GestureEvent e = {GESTURE_PAN, x, y, x - g->last_x, y - g->last_y, d / g->last_distance};
    g->last_x = x;
    g->last_y = y;
    g->last_distance = d;
    return e;
}

GestureEvent gestureFeed(Gesture *g, const GestureOptions *options, const GestureSample *s)
{
    GestureSample free_touches;
    switch (g->state) {
    case GESTURE_DRAWING:
        return drawing(g, options, s);
    case GESTURE_ONE_PANS:
        return onePans(g, s);
    case GESTURE_TWO:
        return twoFingers(g, s);
    case GESTURE_WAITING:
        if (s->count == 0)
            g->state = GESTURE_IDLE;
        return (GestureEvent){GESTURE_NONE};
    default:
        free_touches = withoutHand(options, s);
        return free_touches.count ? fromIdle(g, options, &free_touches) : (GestureEvent){GESTURE_NONE};
    }
}
