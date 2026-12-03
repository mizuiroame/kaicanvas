// SPDX-License-Identifier: AGPL-3.0-or-later
#include "inkcut.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STEP_MIN 16.0f  // Units between the points spread near the path: a quarter of a point at least,
#define STEP_SHARE 1.0f  // and at most the smaller of the eraser's and the point's radius (its cap covers the rest).

typedef struct {
    InkPoint *points;
    int count, capacity;
} Line;

static float pointToSegment(float px, float py, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
    float t = len > 0 ? ((px - ax) * dx + (py - ay) * dy) / len : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    float x = ax + t * dx - px, y = ay + t * dy - py;
    return sqrtf(x * x + y * y);
}

// How near the point is to the eraser's path.
static float toPath(float x, float y, const InkPoint *path, int n)
{
    float best = INFINITY;
    for (int i = 0; i < n; i++) {
        const InkPoint *b = &path[i + 1 < n ? i + 1 : i];
        float d = pointToSegment(x, y, (float)path[i].x, (float)path[i].y, (float)b->x, (float)b->y);
        best = d < best ? d : best;
    }
    return best;
}

static bool push(Line *l, InkPoint p)
{
    if (l->count == l->capacity) {
        int capacity = l->capacity ? l->capacity * 2 : 64;
        InkPoint *more = realloc(l->points, (size_t)capacity * sizeof(*more));
        if (!more)
            return false;
        l->points = more, l->capacity = capacity;
    }
    l->points[l->count++] = p;
    return true;
}

// The stroke's points, with more of them along the segments the path comes near.
static bool spread(const InkItem *item, const InkPoint *path, int n, float radius, Line *out)
{
    const InkPoint *p = item->points;
    if (!push(out, p[0]))
        return false;
    for (int i = 1; i < item->count; i++) {
        float dx = (float)(p[i].x - p[i - 1].x), dy = (float)(p[i].y - p[i - 1].y), len = sqrtf(dx * dx + dy * dy);
        float r = fmaxf(p[i].r, p[i - 1].r);
        float near = toPath(((float)p[i].x + (float)p[i - 1].x) / 2, ((float)p[i].y + (float)p[i - 1].y) / 2, path, n);
        float step = fmaxf(STEP_MIN, fminf(radius, r) * STEP_SHARE);
        int parts = near <= radius + r + len / 2 && len > step ? (int)ceilf(len / step) : 1;
        for (int k = 1; k < parts; k++) {
            float t = (float)k / (float)parts;
            InkPoint q = {(int32_t)lroundf((float)p[i - 1].x + dx * t), (int32_t)lroundf((float)p[i - 1].y + dy * t),
                          (uint16_t)lroundf((float)p[i - 1].r + ((float)p[i].r - (float)p[i - 1].r) * t)};
            if (!push(out, q))
                return false;
        }
        if (!push(out, p[i]))
            return false;
    }
    return true;
}

static void freePieces(InkItem *out, int n);

// Pieces of points (runs of INK_POINTS_MAX at most; a longer one goes on in the next, sharing a point) after the n
// in out. Returns the new count, or INK_CUT_NO_MEMORY with those it made freed.
static int addPieces(const InkItem *item, const InkPoint *points, int count, InkItem *out, int n, int max)
{
    int start = n;
    for (int from = 0; from < count && n < max;) {
        int len = count - from < INK_POINTS_MAX ? count - from : INK_POINTS_MAX;
        InkItem piece = {.kind = item->kind, .color = item->color, .width = item->width, .count = len};
        piece.points = malloc((size_t)len * sizeof(InkPoint));
        if (!piece.points) {
            freePieces(out + start, n - start);
            return INK_CUT_NO_MEMORY;
        }
        memcpy(piece.points, points + from, (size_t)len * sizeof(InkPoint));
        piece.box = inkBoxOf(piece.points, len);
        out[n++] = piece;
        from += len == INK_POINTS_MAX ? len - 1 : len;
    }
    return n;
}

static void freePieces(InkItem *out, int n)
{
    for (int i = 0; i < n; i++)
        inkItemFree(&out[i]);
}

// A closed stroke (it ends where it began) whose first and last pieces meet there: they're one piece.
static int joinEnds(const InkItem *item, InkItem *out, int n)
{
    const InkPoint *a = &item->points[0], *z = &item->points[item->count - 1];
    InkItem *first = &out[0], *last = &out[n - 1];
    if (n < 2 || a->x != z->x || a->y != z->y || first->points[0].x != a->x || first->points[0].y != a->y ||
        last->points[last->count - 1].x != z->x || last->points[last->count - 1].y != z->y ||
        last->count + first->count - 1 > INK_POINTS_MAX)
        return n;
    InkPoint *joined = malloc((size_t)(last->count + first->count - 1) * sizeof(*joined));
    if (!joined)
        return n;  // Two pieces then: the same ink.
    memcpy(joined, last->points, (size_t)last->count * sizeof(*joined));
    memcpy(joined + last->count, first->points + 1, (size_t)(first->count - 1) * sizeof(*joined));
    int count = last->count + first->count - 1;
    inkItemFree(first);
    inkItemFree(last);
    *first = (InkItem){.kind = item->kind, .color = item->color, .width = item->width, .points = joined, .count = count};
    first->box = inkBoxOf(joined, count);
    return n - 1;
}

// A pixel item's cells: those the path goes through (or within radius of their middle) go; the rest is one piece.
static int cutCells(const InkItem *item, const InkPoint *path, int path_count, float radius, InkItem *out, int max)
{
    InkPoint *kept = malloc((size_t)item->count * sizeof(*kept));
    if (!kept)
        return INK_CUT_NO_MEMORY;
    int n = 0;
    for (int i = 0; i < item->count; i++) {
        const InkPoint *p = &item->points[i];
        float reach = radius > (float)p->r ? radius : (float)p->r;
        if (toPath((float)p->x, (float)p->y, path, path_count) >= reach)
            kept[n++] = *p;
    }
    if (n == item->count || n == 0 || max < 1) {
        free(kept);
        return n == item->count ? INK_CUT_UNTOUCHED : 0;
    }
    out[0] = (InkItem){.kind = item->kind, .color = item->color, .width = item->width, .points = kept, .count = n};
    out[0].box = inkBoxOf(kept, n);
    return 1;
}

int inkCut(const InkItem *item, const InkPoint *path, int path_count, float radius, InkItem *out, int max)
{
    if (item->kind == INK_PIXELS && item->count > 0 && path_count > 0)
        return cutCells(item, path, path_count, radius, out, max);
    if (item->kind == INK_TEXT || item->count < 1 || path_count < 1)
        return INK_CUT_UNTOUCHED;
    Line line = {0};
    if (!spread(item, path, path_count, radius, &line)) {
        free(line.points);
        return INK_CUT_NO_MEMORY;
    }
    int n = 0, run = -1;
    bool cut = false;
    for (int i = 0; i <= line.count; i++) {
        bool gone = i < line.count &&
                    toPath((float)line.points[i].x, (float)line.points[i].y, path, path_count) < radius + line.points[i].r;
        cut = cut || gone;
        if (i < line.count && !gone) {
            run = run < 0 ? i : run;
            continue;
        }
        int made = run >= 0 ? addPieces(item, line.points + run, i - run, out, n, max) : n;
        if (made < 0) {
            freePieces(out, n);
            free(line.points);
            return INK_CUT_NO_MEMORY;
        }
        n = made;
        run = -1;
    }
    free(line.points);
    if (!cut) {
        freePieces(out, n);
        return INK_CUT_UNTOUCHED;
    }
    return n > 0 ? joinEnds(item, out, n) : n;
}
