// SPDX-License-Identifier: AGPL-3.0-or-later
#include "stroke.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// perfect-freehand's constants.
#define MIN_STREAMLINE_T 0.15f
#define STREAMLINE_T_RANGE 0.85f
#define RATE_OF_PRESSURE_CHANGE 0.275f
#define FIRST_PRESSURE 0.25f
#define THINNING 0.5f

#define NOISE 8.0f                      // Samples closer than 1/8 pt to the last one are noise.
#define START_NOISE ((float)INK_PT(2))  // The first samples closer than this to the first one, too (or the width).
#define SPACING ((float)INK_PT(1))      // Between the points kept.
#define MIN_RADIUS 8.0f
#define FIRST_CAPACITY 256

void strokeInit(StrokeBuilder *s)
{
    memset(s, 0, sizeof(*s));
}

void strokeFree(StrokeBuilder *s)
{
    free(s->points);
    strokeInit(s);
}

static float clampCoord(float v)
{
    const float max = (float)INK_COORD_MAX;
    if (!(v > -max))  // Also not a number.
        return -max;
    return v > max ? max : v;
}

static InkPoint toPoint(float x, float y, float r)
{
    const float max = (float)INK_RADIUS_MAX;
    r = r < 1.0f ? 1.0f : r > max ? max : r;
    return (InkPoint){(int32_t)lroundf(clampCoord(x)), (int32_t)lroundf(clampCoord(y)), (uint16_t)lroundf(r)};
}

static bool push(StrokeBuilder *s, InkPoint p)
{
    if (s->count > 0) {
        const InkPoint *last = &s->points[s->count - 1];
        if (last->x == p.x && last->y == p.y && last->r == p.r)
            return true;
    }
    if (s->count >= INK_POINTS_MAX)
        return false;
    if (s->count == s->capacity) {
        int capacity = s->capacity ? s->capacity * 2 : FIRST_CAPACITY;
        InkPoint *points = realloc(s->points, (size_t)capacity * sizeof(*points));
        if (!points)
            return false;
        s->points = points;
        s->capacity = capacity;
    }
    s->points[s->count++] = p;
    return true;
}

static float radiusFor(const StrokeBuilder *s)
{
    float size = (float)s->style.width;
    if (!s->style.speed_width)
        return size / 2.0f;
    float r = size * (0.5f - THINNING * (0.5f - s->pressure));
    return r < MIN_RADIUS ? MIN_RADIUS : r;
}

static float catmull(float p0, float p1, float p2, float p3, float t)
{
    return 0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t +
                   (3.0f * p1 - p0 - 3.0f * p2 + p3) * t * t * t);
}

// The points of the curve from b to c (b left out, c included), with a and d around them.
static int curve(const StrokeControl *a, const StrokeControl *b, const StrokeControl *c, const StrokeControl *d,
                 InkPoint *out, int max)
{
    int n = (int)ceilf(hypotf(c->x - b->x, c->y - b->y) / SPACING);
    n = n < 1 ? 1 : n > max ? max : n;
    for (int i = 1; i <= n; i++) {
        float t = (float)i / (float)n;
        out[i - 1] = toPoint(catmull(a->x, b->x, c->x, d->x, t), catmull(a->y, b->y, c->y, d->y, t),
                             b->r + (c->r - b->r) * t);
    }
    return n;
}

// How many control points are kept.
static int kept(const StrokeBuilder *s)
{
    return s->control_count < 4 ? s->control_count : 4;
}

// Adds a control point; the curve up to the one before it is then finished. False when full.
static bool addControl(StrokeBuilder *s, StrokeControl c)
{
    if (s->control_count >= 4)
        memmove(s->control, s->control + 1, 3 * sizeof(c));
    s->control_count++;
    int n = kept(s);
    s->control[n - 1] = c;
    if (n < 3)
        return true;
    InkPoint out[STROKE_TAIL_MAX];  // The first curve has no point before it: its own start stands in.
    const StrokeControl *k = s->control;
    int made = curve(&k[0], &k[n - 3], &k[n - 2], &k[n - 1], out, STROKE_TAIL_MAX);
    for (int i = 0; i < made; i++)
        if (!push(s, out[i]))
            return false;
    return true;
}

bool strokeBegin(StrokeBuilder *s, const StrokeStyle *style, float x, float y)
{
    s->style = *style;
    s->style.width = style->width < 2 ? 2 : style->width > INK_WIDTH_MAX ? INK_WIDTH_MAX : style->width;
    s->style.smoothing = style->smoothing < 0 ? 0 : style->smoothing > 100 ? 100 : style->smoothing;
    s->first_x = s->raw_x = clampCoord(x);
    s->first_y = s->raw_y = clampCoord(y);
    s->pressure = FIRST_PRESSURE;
    s->length = 0;
    s->past_start = false;
    s->control_count = 0;
    s->count = 0;
    float r = radiusFor(s);
    s->active = push(s, toPoint(s->raw_x, s->raw_y, r));
    return s->active && addControl(s, (StrokeControl){s->raw_x, s->raw_y, r});
}

static void updatePressure(StrokeBuilder *s, float distance)
{
    float sp = fminf(1.0f, distance / (float)s->style.width), rp = fminf(1.0f, 1.0f - sp);
    s->pressure = fminf(1.0f, s->pressure + (rp - s->pressure) * (sp * RATE_OF_PRESSURE_CHANGE));
}

bool strokeAdd(StrokeBuilder *s, float x, float y)
{
    if (!s->active)
        return false;
    x = clampCoord(x), y = clampCoord(y);
    if (hypotf(x - s->raw_x, y - s->raw_y) < NOISE)
        return true;
    s->raw_x = x, s->raw_y = y;
    const StrokeControl *last = &s->control[kept(s) - 1];
    float t = MIN_STREAMLINE_T + (1.0f - (float)s->style.smoothing / 100.0f) * STREAMLINE_T_RANGE;
    float nx = last->x + (x - last->x) * t, ny = last->y + (y - last->y) * t;
    float distance = hypotf(nx - last->x, ny - last->y);
    if (!s->past_start) {
        s->length = hypotf(x - s->first_x, y - s->first_y);
        if (s->length < fminf((float)s->style.width, START_NOISE))
            return true;
        s->past_start = true;
    }
    updatePressure(s, distance);
    return addControl(s, (StrokeControl){nx, ny, radiusFor(s)});
}

int strokeTail(const StrokeBuilder *s, InkPoint *out)
{
    if (!s->active)
        return 0;
    int n = kept(s), made = 0;
    const StrokeControl *c = &s->control[n - 1];
    StrokeControl end = {s->raw_x, s->raw_y, c->r};
    if (n >= 2)
        made = curve(n >= 3 ? &s->control[n - 3] : &s->control[n - 2], &s->control[n - 2], c, &end, out,
                     STROKE_TAIL_MAX - 1);
    out[made++] = toPoint(end.x, end.y, end.r);
    return made;
}

void strokeMakeStraight(StrokeBuilder *s)
{
    if (!s->active)
        return;
    float r = (float)s->style.width / 2.0f;
    s->count = 0;
    push(s, toPoint(s->first_x, s->first_y, r));
    s->control_count = 1;
    s->control[0] = (StrokeControl){s->raw_x, s->raw_y, r};
}

void strokeEnd(StrokeBuilder *s)
{
    if (!s->active)
        return;
    InkPoint tail[STROKE_TAIL_MAX];
    int n = strokeTail(s, tail);
    for (int i = 0; i < n; i++) {
        if (!push(s, tail[i])) {  // Full: its last point is where the finger was lifted.
            s->points[s->count - 1] = tail[n - 1];
            break;
        }
    }
    s->active = false;
}

void strokeCancel(StrokeBuilder *s)
{
    s->active = false;
    s->count = 0;
}
