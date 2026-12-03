// SPDX-License-Identifier: AGPL-3.0-or-later
// The GLSL in inkgl.c (GRAIN_GLSL) is this file's brushGrain and brushSoft, step by step: change both.
#include "brush.h"

#include <math.h>

#include "lang.h"

const char *brushName(Brush brush)
{
    static const char *const NAMES[BRUSH_COUNT] = {N_("Pen"), N_("Pencil"), N_("Marker"), N_("Soft brush"),
                                                   N_("Calligraphy")};
    return NAMES[brush >= 0 && brush < BRUSH_COUNT ? (int)brush : 0];
}

InkKind brushKind(Brush brush)
{
    switch (brush) {
    case BRUSH_PENCIL:
        return INK_PENCIL;
    case BRUSH_MARKER:
        return INK_MARKER;
    case BRUSH_SOFT:
        return INK_SOFT;
    default:
        return INK_PEN;
    }
}

bool brushSpeedWidth(Brush brush, bool setting)
{
    if (brush == BRUSH_PENCIL)
        return true;
    return brush == BRUSH_MARKER || brush == BRUSH_CALLIGRAPHY ? false : setting;
}

void brushNib(InkPoint *points, int count)
{
    const float edge = -0.78539816f;  // The nib's edge, up to the right (y grows down): thin hairlines that way.
    for (int i = 0; i < count; i++) {
        const InkPoint *a = &points[i > 0 ? i - 1 : i], *b = &points[i + 1 < count ? i + 1 : i];
        float dx = (float)(b->x - a->x), dy = (float)(b->y - a->y);
        float across = count < 2 || (dx == 0 && dy == 0) ? 0.6f : fabsf(sinf(atan2f(dy, dx) - edge));
        float r = (float)points[i].r * (BRUSH_NIB_THIN + (1 - BRUSH_NIB_THIN) * across);
        points[i].r = (uint16_t)(r < 1 ? 1 : r + 0.5f);
    }
}

static uint32_t hash(int32_t x, int32_t y)
{
    uint32_t h = (uint32_t)x * 0x8DA6B343u ^ (uint32_t)y * 0xD8163841u;
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    h ^= h >> 15;
    return h;
}

static float lattice(int32_t x, int32_t y)
{
    return (float)(hash(x, y) & 0xFFFFu) / 65535.0f;
}

static float mixf(float a, float b, float t)  // GLSL's mix.
{
    return a * (1.0f - t) + b * t;
}

float brushGrain(float x, float y)
{
    float gx = x / BRUSH_GRAIN_UNITS, gy = y / BRUSH_GRAIN_UNITS;
    float fx0 = floorf(gx), fy0 = floorf(gy);
    int32_t ix = (int32_t)fx0, iy = (int32_t)fy0;
    float fx = gx - fx0, fy = gy - fy0;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    float a = mixf(lattice(ix, iy), lattice(ix + 1, iy), fx);
    float b = mixf(lattice(ix, iy + 1), lattice(ix + 1, iy + 1), fx);
    return 0.45f + 0.55f * mixf(a, b, fy);
}

float brushSoft(float d, float reach)
{
    float k = (reach - d) / fmaxf(reach, 1e-6f);
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    return k * k * (3.0f - 2.0f * k);
}
