// SPDX-License-Identifier: AGPL-3.0-or-later
// From the samples of a finger (or the mouse, or a stick) to a stroke's
// points: noise left out, smoothed, its width from the speed if wanted, and
// points evenly spread along a Catmull-Rom curve. The smoothing and the
// simulated pressure are perfect-freehand's getStrokePoints and
// simulatePressure (MIT, (c) 2021 Stephen Ruiz Ltd: third_party/perfect-freehand-MIT.txt),
// done sample by sample: however the samples are split in frames, the stroke is the same.
#pragma once

#include "ink.h"

#define STROKE_TAIL_MAX 512

typedef struct {
    int width;         // The stroke's diameter, units.
    int smoothing;     // 0 (as drawn) to 100.
    bool speed_width;  // Thinner when fast.
} StrokeStyle;

typedef struct {
    float x, y, r;
} StrokeControl;

typedef struct {
    StrokeStyle style;
    bool active;
    float first_x, first_y, raw_x, raw_y;  // The first sample, and the last one.
    float pressure, length;
    bool past_start;                       // Far enough from the first sample to not be noise.
    StrokeControl control[4];              // The curve's last ones, oldest first.
    int control_count;                     // In all (control keeps the last four).
    InkPoint *points;                      // Finished: they won't change.
    int count, capacity;
} StrokeBuilder;

void strokeInit(StrokeBuilder *s);
void strokeFree(StrokeBuilder *s);
// Begins a stroke at (x, y), units. False if there's no memory.
bool strokeBegin(StrokeBuilder *s, const StrokeStyle *style, float x, float y);
// The next sample. False when the stroke is full (or there's no memory): end it and begin another there.
bool strokeAdd(StrokeBuilder *s, float x, float y);
// The points after the finished ones, up to where the finger is, for drawing: up to STROKE_TAIL_MAX into out; how many.
int strokeTail(const StrokeBuilder *s, InkPoint *out);
// A straight line instead of everything drawn so far, from the first sample to the last (then strokeEnd it).
void strokeMakeStraight(StrokeBuilder *s);
// Ends it: s->points has the whole stroke (s->count at least 1).
void strokeEnd(StrokeBuilder *s);
void strokeCancel(StrokeBuilder *s);
