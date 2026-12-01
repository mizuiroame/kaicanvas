// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ink.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

InkBox inkBoxEmpty(void)
{
    return (InkBox){2 * INK_COORD_MAX, 2 * INK_COORD_MAX, -2 * INK_COORD_MAX, -2 * INK_COORD_MAX};
}

InkBox inkBoxJoin(InkBox a, InkBox b)
{
    return (InkBox){a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1,
                    a.y1 > b.y1 ? a.y1 : b.y1};
}

bool inkBoxMeets(InkBox a, InkBox b)
{
    return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1;
}

InkBox inkBoxOf(const InkPoint *points, int count)
{
    InkBox box = inkBoxEmpty();
    for (int i = 0; i < count; i++) {
        const InkPoint *p = &points[i];
        box = inkBoxJoin(box, (InkBox){p->x - p->r, p->y - p->r, p->x + p->r, p->y + p->r});
    }
    return box;
}

// The square of the distance between the point p and the segment a-b.
static float pointToSegment(float px, float py, float ax, float ay, float bx, float by)
{
    float ex = bx - ax, ey = by - ay, len = ex * ex + ey * ey;
    float t = len > 0 ? ((px - ax) * ex + (py - ay) * ey) / len : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    float dx = px - ax - t * ex, dy = py - ay - t * ey;
    return dx * dx + dy * dy;
}

static bool segmentsCross(const float a[4], const float b[4])
{
    float rx = a[2] - a[0], ry = a[3] - a[1], sx = b[2] - b[0], sy = b[3] - b[1];
    float cross = rx * sy - ry * sx;
    if (cross == 0)
        return false;
    float t = ((b[0] - a[0]) * sy - (b[1] - a[1]) * sx) / cross, u = ((b[0] - a[0]) * ry - (b[1] - a[1]) * rx) / cross;
    return t >= 0 && t <= 1 && u >= 0 && u <= 1;
}

static float segmentToSegment(const float a[4], const float b[4])
{
    if (segmentsCross(a, b))
        return 0;
    float d = pointToSegment(a[0], a[1], b[0], b[1], b[2], b[3]);
    d = fminf(d, pointToSegment(a[2], a[3], b[0], b[1], b[2], b[3]));
    d = fminf(d, pointToSegment(b[0], b[1], a[0], a[1], a[2], a[3]));
    return fminf(d, pointToSegment(b[2], b[3], a[0], a[1], a[2], a[3]));
}

bool inkTouches(const InkItem *item, float x0, float y0, float x1, float y1, float radius)
{
    if (fminf(x0, x1) - radius > item->box.x1 || fmaxf(x0, x1) + radius < item->box.x0 ||
        fminf(y0, y1) - radius > item->box.y1 || fmaxf(y0, y1) + radius < item->box.y0)
        return false;
    const float path[4] = {x0, y0, x1, y1};
    for (int i = 0; i < item->count; i++) {
        const InkPoint *p = &item->points[i], *q = i + 1 < item->count ? p + 1 : p;
        const float piece[4] = {(float)p->x, (float)p->y, (float)q->x, (float)q->y};
        float reach = radius + (p->r > q->r ? p->r : q->r);
        if (segmentToSegment(path, piece) <= reach * reach)
            return true;
    }
    return false;
}

void inkItemFree(InkItem *item)
{
    free(item->points);
    *item = (InkItem){0};
}

bool inkItemCopy(InkItem *out, const InkItem *item)
{
    size_t size = (size_t)item->count * sizeof(InkPoint);
    InkPoint *points = malloc(size ? size : 1);
    if (!points)
        return false;
    memcpy(points, item->points, size);
    *out = *item;
    out->points = points;
    return true;
}

// --- The saved form ---

static int putNumber(uint8_t *out, uint32_t v)
{
    int n = 0;
    while (v >= 0x80) {
        out[n++] = (uint8_t)(v | 0x80);
        v >>= 7;
    }
    out[n++] = (uint8_t)v;
    return n;
}

static int putSigned(uint8_t *out, int32_t v)
{
    return putNumber(out, ((uint32_t)v << 1) ^ (uint32_t)(v >> 31));
}

typedef struct {
    const uint8_t *data;
    int size, at;
    bool bad;
} Reader;

static uint32_t getNumber(Reader *r)
{
    uint32_t v = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        if (r->at >= r->size)
            break;
        uint8_t b = r->data[r->at++];
        if (shift == 28 && b > 0x0F)
            break;
        v |= (uint32_t)(b & 0x7F) << shift;
        if (!(b & 0x80))
            return v;
    }
    r->bad = true;
    return 0;
}

static int32_t getSigned(Reader *r)
{
    uint32_t v = getNumber(r);
    return (int32_t)(v >> 1) ^ -(int32_t)(v & 1);
}

static bool pointOk(int64_t x, int64_t y, int64_t r)
{
    return x >= -INK_COORD_MAX && x <= INK_COORD_MAX && y >= -INK_COORD_MAX && y <= INK_COORD_MAX && r >= 0 &&
           r <= INK_RADIUS_MAX;
}

int inkEncode(const InkPoint *points, int count, uint8_t *out)
{
    if (count < 1 || count > INK_POINTS_MAX)
        return 0;
    int n = 0;
    out[n++] = INK_CODEC_VERSION;
    n += putNumber(out + n, (uint32_t)count);
    InkPoint last = {0};
    for (int i = 0; i < count; i++) {
        const InkPoint *p = &points[i];
        if (!pointOk(p->x, p->y, p->r))
            return 0;
        n += putSigned(out + n, p->x - last.x);
        n += putSigned(out + n, p->y - last.y);
        n += putSigned(out + n, (int32_t)p->r - last.r);
        last = *p;
    }
    return n;
}

InkPoint *inkDecode(const uint8_t *data, int size, int *count)
{
    if (!data || size < 5 || data[0] != INK_CODEC_VERSION)
        return NULL;
    Reader r = {data, size, 1, false};
    uint32_t n = getNumber(&r);
    if (r.bad || n < 1 || n > INK_POINTS_MAX || (int64_t)n * 3 > size)  // Each point takes 3 bytes at least.
        return NULL;
    InkPoint *points = malloc(n * sizeof(*points));
    if (!points)
        return NULL;
    int64_t x = 0, y = 0, radius = 0;
    for (uint32_t i = 0; i < n; i++) {
        x += getSigned(&r), y += getSigned(&r), radius += getSigned(&r);
        if (r.bad || !pointOk(x, y, radius)) {
            free(points);
            return NULL;
        }
        points[i] = (InkPoint){(int32_t)x, (int32_t)y, (uint16_t)radius};
    }
    if (r.at != size) {
        free(points);
        return NULL;
    }
    *count = (int)n;
    return points;
}
