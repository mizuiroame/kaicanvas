// SPDX-License-Identifier: AGPL-3.0-or-later
#include "inkcpu.h"

#include "brush.h"
#include "inktext.h"
#include "pixel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    float x, y, r;
} Spot;

static Spot toPixels(InkView v, const InkPoint *p)
{
    return (Spot){((float)p->x - v.ox) * v.scale, ((float)p->y - v.oy) * v.scale, (float)p->r * v.scale};
}

// The whole pixels from..to (not included) that a..b touches, within 0..limit.
static void pixelSpan(float a, float b, int limit, int *from, int *to)
{
    float f = floorf(a), t = ceilf(b);
    *from = f < 0 ? 0 : f > (float)limit ? limit : (int)f;
    *to = t < 0 ? 0 : t > (float)limit ? limit : (int)t;
}

// A pixel's coverage by shading (inkShading), k its distance inside the edge, d from the middle.
static float shaded(int shading, float k, float d, float reach, InkView v, int x, int y)
{
    if (shading == 2)
        return brushSoft(d, reach);
    float c = k > 1 ? 1 : k;
    return shading == 1 ? c * brushGrain(((float)x + 0.5f) / v.scale + v.ox, ((float)y + 0.5f) / v.scale + v.oy) : c;
}

// The capsule from a to b, its coverage kept where it's larger than the mask's.
static void maskCapsule(uint8_t *mask, int w, int h, Spot a, Spot b, InkBox *box, int shading, InkView v)
{
    int x0, x1, y0, y1;
    pixelSpan(fminf(a.x - a.r, b.x - b.r) - 1, fmaxf(a.x + a.r, b.x + b.r) + 1, w, &x0, &x1);
    pixelSpan(fminf(a.y - a.r, b.y - b.r) - 1, fmaxf(a.y + a.r, b.y + b.r) + 1, h, &y0, &y1);
    if (x1 <= x0 || y1 <= y0)
        return;
    *box = inkBoxJoin(*box, (InkBox){x0, y0, x1 - 1, y1 - 1});
    float ex = b.x - a.x, ey = b.y - a.y, inv = 1.0f / fmaxf(ex * ex + ey * ey, 1e-6f);
    for (int y = y0; y < y1; y++) {
        uint8_t *row = mask + (size_t)y * w;
        float dy = (float)y + 0.5f - a.y;
        for (int x = x0; x < x1; x++) {
            float dx = (float)x + 0.5f - a.x;
            float t = (dx * ex + dy * ey) * inv;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float px = dx - t * ex, py = dy - t * ey, reach = a.r + (b.r - a.r) * t + 0.5f;
            float d2 = px * px + py * py;
            if (d2 >= reach * reach)
                continue;
            float d = sqrtf(d2);
            uint8_t m = (uint8_t)(shaded(shading, reach - d, d, reach, v, x, y) * 255.0f + 0.5f);
            if (m > row[x])
                row[x] = m;
        }
    }
}

void inkCpuMaskOf(uint8_t *mask, int w, int h, InkView view, InkKind kind, const InkPoint *points, int count,
                  InkBox *box)
{
    int s = inkShading(kind);
    *box = inkBoxEmpty();
    if (count == 1)
        maskCapsule(mask, w, h, toPixels(view, points), toPixels(view, points), box, s, view);
    for (int i = 0; i + 1 < count; i++)
        maskCapsule(mask, w, h, toPixels(view, &points[i]), toPixels(view, &points[i + 1]), box, s, view);
}

void inkCpuMask(uint8_t *mask, int w, int h, InkView view, const InkPoint *points, int count, InkBox *box)
{
    inkCpuMaskOf(mask, w, h, view, INK_PEN, points, count, box);
}

static unsigned over(unsigned under, unsigned color, unsigned m)
{
    return (under * (255 - m) + color * m + 127) / 255;
}

static unsigned multiply(unsigned under, unsigned color, unsigned m)
{
    return (under * (255 * 255 - m * (255 - color)) + 255 * 255 / 2) / (255 * 255);
}

// The mask's box in color onto the pixels; the mask is left clean there.
static void compose(const InkTarget *t, InkBox box, InkKind kind, uint32_t color)
{
    const unsigned c[3] = {color >> 16 & 0xFF, color >> 8 & 0xFF, color & 0xFF};
    for (int y = box.y0; y <= box.y1; y++) {
        uint32_t *row = t->pixels + (size_t)y * t->stride;
        uint8_t *mask = t->mask + (size_t)y * t->w;
        for (int x = box.x0; x <= box.x1; x++) {
            unsigned m = mask[x];
            if (!m)
                continue;
            if (kind == INK_MARKER)
                m = (m * 3 + 2) / 4;  // BRUSH_MARKER_ALPHA.
            uint32_t out = 0xFF000000u;
            for (int i = 0; i < 3; i++) {
                unsigned under = row[x] >> (8 * i) & 0xFF;
                out |= (kind == INK_HIGHLIGHTER ? multiply(under, c[i], m) : over(under, c[i], m)) << (8 * i);
            }
            row[x] = out;
        }
        memset(mask + box.x0, 0, (size_t)(box.x1 - box.x0 + 1));
    }
}

void inkCpuStroke(const InkTarget *t, InkView view, InkKind kind, uint32_t color, const InkPoint *points, int count)
{
    InkBox box;
    inkCpuMaskOf(t->mask, t->w, t->h, view, kind, points, count, &box);
    if (box.x1 >= box.x0)
        compose(t, box, kind, color);
}

void inkCpuItem(const InkTarget *t, InkView view, const InkItem *item)
{
    if (item->kind != INK_TEXT && item->kind != INK_PIXELS) {
        inkCpuStroke(t, view, item->kind, item->color, item->points, item->count);
        return;
    }
    InkBox box;
    if (item->kind == INK_PIXELS)
        inkPixelsMask(t->mask, t->w, t->h, view, item, &box);
    else
        inkTextMask(t->mask, t->w, t->h, view, item, &box);
    if (box.x1 >= box.x0)
        compose(t, box, INK_PEN, item->color);
}

void inkCpuPaper(const InkTarget *t, InkView view, const Page *page)
{
    for (int y = 0; y < t->h; y++)
        for (int x = 0; x < t->w; x++)
            t->pixels[(size_t)y * t->stride + x] = 0xFF000000u | PAPER_COLOR;
    memset(t->mask, 0, (size_t)t->w * t->h);
    InkPoint *points = malloc(PAPER_POINTS_MAX * sizeof(*points));
    if (!points)
        return;  // The paper without its lines.
    uint32_t color;
    int n = paperPoints(page, inkViewBox(view, t->w, t->h), points, PAPER_POINTS_MAX, &color);
    InkBox all = inkBoxEmpty();
    for (int i = 0; i + 1 < n; i += 2) {
        InkBox box;
        inkCpuMask(t->mask, t->w, t->h, view, &points[i], 2, &box);
        all = inkBoxJoin(all, box);
    }
    if (all.x1 >= all.x0)
        compose(t, all, INK_PEN, color);
    free(points);
}

static void layerItems(const InkTarget *t, InkView view, const Page *page, int32_t layer, InkBox shown)
{
    for (int i = 0; i < page->item_count; i++) {
        const InkItem *item = &page->items[i];
        if (item->layer == layer && pageShows(item) && inkBoxMeets(item->box, shown))
            inkCpuItem(t, view, item);
    }
}

// The layer just drawn, mixed with what was under it (under: w x h pixels) at alpha.
static void fade(const InkTarget *t, const uint32_t *under, unsigned alpha)
{
    for (int y = 0; y < t->h; y++) {
        uint32_t *row = t->pixels + (size_t)y * t->stride;
        const uint32_t *was = under + (size_t)y * t->w;
        for (int x = 0; x < t->w; x++) {
            if (row[x] == was[x])
                continue;
            uint32_t out = 0xFF000000u;
            for (int i = 0; i < 24; i += 8)
                out |= over(was[x] >> i & 0xFF, row[x] >> i & 0xFF, alpha) << i;
            row[x] = out;
        }
    }
}

static void keepUnder(const InkTarget *t, uint32_t *under)
{
    for (int y = 0; y < t->h; y++)
        memcpy(under + (size_t)y * t->w, t->pixels + (size_t)y * t->stride, (size_t)t->w * sizeof(*under));
}

void inkCpuPage(const InkTarget *t, InkView view, const Page *page)
{
    inkCpuPaper(t, view, page);
    InkBox shown = inkViewBox(view, t->w, t->h);
    uint32_t *under = NULL;
    for (int k = 0; k < page->layers.count; k++) {
        const Layer *l = &page->layers.at[k];
        if (l->hidden || l->opacity == 0 || !inkLayerHasItems(page, k, shown))
            continue;
        bool faded = l->opacity < 100 && (under || (under = malloc((size_t)t->w * t->h * sizeof(*under))));
        if (faded)
            keepUnder(t, under);
        layerItems(t, view, page, l->id, shown);
        if (faded)
            fade(t, under, inkLayerAlpha(l->opacity));
    }
    free(under);
}
