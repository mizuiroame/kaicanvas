// SPDX-License-Identifier: AGPL-3.0-or-later
// What the fingers on the canvas mean: one draws, two pan and zoom, and extra
// touches (a palm) are left out. Pure: fed with every sample of the panel.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define GESTURE_TOUCHES 16
#define GESTURE_SECOND_NS 120000000ull  // A second finger this soon, with the first
#define GESTURE_SECOND_PX 12.0f         // moved less than this: pan and zoom, not a stroke.

typedef struct {
    uint32_t id;
    float x, y;  // Layout pixels.
} GestureTouch;

typedef struct {
    GestureTouch touches[GESTURE_TOUCHES];
    int count;
    uint64_t time_ns;
} GestureSample;

typedef enum {
    GESTURE_NONE,
    GESTURE_BEGIN,   // A stroke begins at x, y,
    GESTURE_MOVE,    // goes on to x, y,
    GESTURE_END,     // ends (where it was),
    GESTURE_CANCEL,  // or wasn't one: take it back.
    GESTURE_PAN,     // The page moves by dx, dy and zooms by zoom around x, y.
} GestureKind;

typedef struct {
    GestureKind kind;
    float x, y, dx, dy, zoom;
} GestureEvent;

typedef struct {
    bool finger_pans;   // One finger moves the page instead of drawing.
    float hand_top;     // Fingers that come down below this line don't draw (0: no such zone): for the hand.
} GestureOptions;

typedef struct {
    enum { GESTURE_IDLE, GESTURE_DRAWING, GESTURE_ONE_PANS, GESTURE_TWO, GESTURE_WAITING } state;
    uint32_t first, second;        // The fingers followed.
    float start_x, start_y, last_x, last_y, last_distance;
    bool moved;                    // The stroke went GESTURE_SECOND_PX away.
    uint64_t start_ns;
} Gesture;

void gestureReset(Gesture *g);
// The next sample: what it does. At most one thing.
GestureEvent gestureFeed(Gesture *g, const GestureOptions *options, const GestureSample *sample);
