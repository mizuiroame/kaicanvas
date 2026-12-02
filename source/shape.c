// SPDX-License-Identifier: AGPL-3.0-or-later
#include "shape.h"

#include <math.h>

#include "lang.h"

#define ELLIPSE_SIDES 96
#define ARROW_ANGLE 0.45f          // Of each side of the head to the shaft, radians (about 26 degrees).
#define ARROW_HEAD_MIN INK_PT(10)  // The head's length: at least this, and four times the radius,
#define ARROW_HEAD_SHARE 0.35f     // but no more than this share of the arrow.
#define PI_F 3.14159265f

static InkPoint at(float x, float y, int r)
{
    float lim = (float)(INK_COORD_MAX - INK_RADIUS_MAX);
    x = x < -lim ? -lim : x > lim ? lim : x;
    y = y < -lim ? -lim : y > lim ? lim : y;
    r = r < 1 ? 1 : r > INK_RADIUS_MAX ? INK_RADIUS_MAX : r;
    return (InkPoint){(int32_t)lroundf(x), (int32_t)lroundf(y), (uint16_t)r};
}

static int arrow(float x0, float y0, float x1, float y1, int r, InkPoint *out)
{
    float dx = x1 - x0, dy = y1 - y0, length = sqrtf(dx * dx + dy * dy);
    out[0] = at(x0, y0, r);
    out[1] = at(x1, y1, r);
    if (length < 1)
        return 2;
    float head = fmaxf(ARROW_HEAD_MIN, 4.0f * (float)r);
    head = fminf(head, length * ARROW_HEAD_SHARE);
    float back = atan2f(-dy, -dx);  // From the tip, back along the shaft.
    out[2] = at(x1 + head * cosf(back + ARROW_ANGLE), y1 + head * sinf(back + ARROW_ANGLE), r);
    out[3] = out[1];
    out[4] = at(x1 + head * cosf(back - ARROW_ANGLE), y1 + head * sinf(back - ARROW_ANGLE), r);
    return 5;
}

int shapePoints(ShapeKind kind, float x0, float y0, float x1, float y1, int r, InkPoint *out)
{
    switch (kind) {
    case SHAPE_RECTANGLE:
        out[0] = at(x0, y0, r);
        out[1] = at(x1, y0, r);
        out[2] = at(x1, y1, r);
        out[3] = at(x0, y1, r);
        out[4] = out[0];
        return 5;
    case SHAPE_ELLIPSE: {
        float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, rx = fabsf(x1 - x0) / 2, ry = fabsf(y1 - y0) / 2;
        for (int i = 0; i < ELLIPSE_SIDES; i++) {
            float a = 2 * PI_F * (float)i / ELLIPSE_SIDES;
            out[i] = at(cx + rx * cosf(a), cy + ry * sinf(a), r);
        }
        out[ELLIPSE_SIDES] = out[0];
        return ELLIPSE_SIDES + 1;
    }
    case SHAPE_ARROW:
        return arrow(x0, y0, x1, y1, r, out);
    default:
        out[0] = at(x0, y0, r);
        out[1] = at(x1, y1, r);
        return 2;
    }
}

const char *shapeName(ShapeKind kind)
{
    static const char *const NAMES[SHAPE_COUNT] = {N_("Line"), N_("Rectangle"), N_("Ellipse"), N_("Arrow")};
    return NAMES[kind >= 0 && kind < SHAPE_COUNT ? (int)kind : 0];
}
