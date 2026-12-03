// SPDX-License-Identifier: AGPL-3.0-or-later
// A page's drawing as PDF operators (pdf.c writes the file around them).
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "inktext.h"
#include "inkview.h"
#include "pdf_private.h"
#include "stb_truetype.h"

#define BEZIER_CIRCLE 0.5523f  // Of a quarter circle's control points.

void bufAdd(Buf *b, const void *data, size_t size)
{
    if (!b->ok || size == 0)
        return;
    if (b->size + size > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (cap < b->size + size)
            cap *= 2;
        unsigned char *more = realloc(b->data, cap);
        if (!more) {
            b->ok = false;
            return;
        }
        b->data = more, b->cap = cap;
    }
    memcpy(b->data + b->size, data, size);
    b->size += size;
}

void bufPrintf(Buf *b, const char *format, ...)
{
    char line[256];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (n < 0 || n >= (int)sizeof(line))
        b->ok = false;
    else
        bufAdd(b, line, (size_t)n);
}

static void color(Buf *b, uint32_t rgb, const char *op)
{
    bufPrintf(b, "%.3f %.3f %.3f %s\n", (rgb >> 16 & 255) / 255.0, (rgb >> 8 & 255) / 255.0, (rgb & 255) / 255.0, op);
}

static void circle(Buf *b, float x, float y, float r)
{
    float k = r * BEZIER_CIRCLE;
    bufPrintf(b, "%.1f %.1f m\n", x + r, y);
    bufPrintf(b, "%.1f %.1f %.1f %.1f %.1f %.1f c\n", x + r, y + k, x + k, y + r, x, y + r);
    bufPrintf(b, "%.1f %.1f %.1f %.1f %.1f %.1f c\n", x - k, y + r, x - r, y + k, x - r, y);
    bufPrintf(b, "%.1f %.1f %.1f %.1f %.1f %.1f c\n", x - r, y - k, x - k, y - r, x, y - r);
    bufPrintf(b, "%.1f %.1f %.1f %.1f %.1f %.1f c h\n", x + k, y - r, x + r, y - k, x + r, y);
}

// The outline between two circles (their tangents), turning the way circle() does, so a nonzero fill joins them.
static void segmentHull(Buf *b, const InkPoint *p, const InkPoint *q)
{
    float dx = (float)(q->x - p->x), dy = (float)(q->y - p->y), d = sqrtf(dx * dx + dy * dy);
    float r0 = p->r, r1 = q->r;
    if (d <= fabsf(r0 - r1) || d == 0)
        return;  // One circle holds the other.
    float ux = dx / d, uy = dy / d, s = (r0 - r1) / d, c = sqrtf(1 - s * s);
    float ax = s * ux - c * uy, ay = s * uy + c * ux, bx = s * ux + c * uy, by = s * uy - c * ux;
    float pts[4][2] = {{p->x + r0 * ax, p->y + r0 * ay}, {q->x + r1 * ax, q->y + r1 * ay},
                       {q->x + r1 * bx, q->y + r1 * by}, {p->x + r0 * bx, p->y + r0 * by}};
    float area = 0;
    for (int i = 0; i < 4; i++)
        area += pts[i][0] * pts[(i + 1) % 4][1] - pts[(i + 1) % 4][0] * pts[i][1];
    for (int i = 0; i < 4; i++) {
        int k = area > 0 ? i : 3 - i;
        bufPrintf(b, "%.1f %.1f %s\n", pts[k][0], pts[k][1], i ? "l" : "m");
    }
    bufAdd(b, "h\n", 2);
}

static bool sameRadius(const InkPoint *points, int count)
{
    for (int i = 1; i < count; i++)
        if (points[i].r != points[0].r)
            return false;
    return points[0].r > 0;
}

// Pixel art: each cell a square, filled.
static void cells(Buf *b, const InkItem *item)
{
    bufAdd(b, "q\n", 2);
    color(b, item->color, "rg");
    for (int i = 0; i < item->count; i++) {
        const InkPoint *p = &item->points[i];
        bufPrintf(b, "%d %d %d %d re\n", (int)(p->x - p->r), (int)(p->y - p->r), p->r * 2, p->r * 2);
    }
    bufAdd(b, "f Q\n", 4);
}

// The stroke's shape, its radii times scale, painted; no newline: the caller's " Q" follows.
static void strokeShape(Buf *b, const InkItem *item, float scale)
{
    const InkPoint *pt = item->points;
    if (item->count > 1 && sameRadius(pt, item->count)) {
        color(b, item->color, "RG");
        bufPrintf(b, "%ld w 1 J 1 j\n", lroundf((float)pt[0].r * 2 * scale));
        for (int i = 0; i < item->count; i++)
            bufPrintf(b, "%d %d %s\n", (int)pt[i].x, (int)pt[i].y, i ? "l" : "m");
        bufAdd(b, "S", 1);
        return;
    }
    color(b, item->color, "rg");
    InkPoint prev = {0};
    for (int i = 0; i < item->count; i++) {
        InkPoint p = pt[i];
        p.r = (uint16_t)lroundf((float)p.r * scale);
        if (p.r > 0)
            circle(b, (float)p.x, (float)p.y, p.r);
        if (i > 0)
            segmentHull(b, &prev, &p);
        prev = p;
    }
    bufAdd(b, "f", 1);
}

// The highlighter multiplies; a marker's and a pencil's ink let what's under them through (pdf_private.h's
// PDF_BRUSH_STATES); a soft brush is four rings, each narrower and stronger, as its edge fades.
static void stroke(Buf *b, const InkItem *item)
{
    if (item->kind == INK_SOFT) {
        for (int ring = 1; ring <= 4; ring++) {
            bufPrintf(b, "q /S%d gs\n", ring);
            strokeShape(b, item, (float)(5 - ring) / 4.0f);
            bufAdd(b, " Q\n", 3);
        }
        return;
    }
    const char *state = item->kind == INK_HIGHLIGHTER ? "q /M gs\n"
                        : item->kind == INK_MARKER    ? "q /B1 gs\n"
                        : item->kind == INK_PENCIL    ? "q /B2 gs\n"
                                                      : "q\n";
    bufAdd(b, state, strlen(state));
    strokeShape(b, item, 1.0f);
    bufAdd(b, " Q\n", 3);
}

// A glyph of another font than the embedded one: its outline, filled.
static void outline(Buf *b, int face, int glyph, float x, float y, float scale)
{
    stbtt_fontinfo info;
    const unsigned char *data = inkTextFaceData(face);
    if (!data || !stbtt_InitFont(&info, data, stbtt_GetFontOffsetForIndex(data, 0)))
        return;
    stbtt_vertex *v = NULL;
    int n = stbtt_GetGlyphShape(&info, glyph, &v);
    float cx = 0, cy = 0;
    for (int i = 0; i < n; i++) {
        float px = x + v[i].x * scale, py = y - v[i].y * scale;
        float qx = x + v[i].cx * scale, qy = y - v[i].cy * scale;
        if (v[i].type == STBTT_vmove)
            bufPrintf(b, "%.1f %.1f m\n", px, py);
        else if (v[i].type == STBTT_vline)
            bufPrintf(b, "%.1f %.1f l\n", px, py);
        else if (v[i].type == STBTT_vcurve)  // A quadratic as a cubic.
            bufPrintf(b, "%.1f %.1f %.1f %.1f %.1f %.1f c\n", cx + (qx - cx) * 2 / 3, cy + (qy - cy) * 2 / 3,
                      px + (qx - px) * 2 / 3, py + (qy - py) * 2 / 3, px, py);
        else
            bufPrintf(b, "%.1f %.1f %.1f %.1f %.1f %.1f c\n", qx, qy, x + v[i].cx1 * scale, y - v[i].cy1 * scale,
                      px, py);
        cx = px, cy = py;
    }
    if (n > 0)
        bufAdd(b, "f\n", 2);
    stbtt_FreeShape(&info, v);
}

typedef struct {
    Buf *b;
    PdfGlyphs *glyphs;
    float size;
} TextJob;

static void textGlyph(void *context, int face, int glyph, uint32_t character, float x, float y, float scale)
{
    TextJob *t = context;
    if (face != 0) {
        outline(t->b, face, glyph, x, y, scale);
        return;
    }
    if (glyph >= 0 && glyph < t->glyphs->count) {
        t->glyphs->used[glyph] = true;
        if (!t->glyphs->chars[glyph] && character > ' ')
            t->glyphs->chars[glyph] = character;
    }
    bufPrintf(t->b, "BT /F1 %.1f Tf 1 0 0 -1 %.1f %.1f Tm <%04X> Tj ET\n", t->size, x, y, glyph & 0xFFFF);
}

static void text(Buf *b, PdfGlyphs *glyphs, const InkItem *item)
{
    TextJob t = {b, glyphs, (float)item->width};
    bufAdd(b, "q\n", 2);
    color(b, item->color, "rg");
    inkTextGlyphs(item, textGlyph, &t);
    bufAdd(b, "Q\n", 2);
}

static void paper(Buf *b, const Page *page)
{
    color(b, PAPER_COLOR, "rg");
    bufPrintf(b, "0 0 %d %d re f\n", page->w, page->h);
    InkPoint *points = malloc(PAPER_POINTS_MAX * sizeof(*points));
    if (!points) {
        b->ok = false;
        return;
    }
    uint32_t rgb;
    int n = paperPoints(page, (InkBox){0, 0, page->w, page->h}, points, PAPER_POINTS_MAX, &rgb);
    if (n > 0) {
        bufAdd(b, "q 1 J\n", 6);
        color(b, rgb, "RG");
        for (int i = 0, r = -1; i + 1 < n; i += 2, bufAdd(b, "S\n", 2)) {
            if (points[i].r != r)
                bufPrintf(b, "%d w\n", (r = points[i].r) * 2);
            bufPrintf(b, "%d %d m %d %d l\n", (int)points[i].x, (int)points[i].y, (int)points[i + 1].x,
                      (int)points[i + 1].y);
        }
        bufAdd(b, "Q\n", 2);
    }
    free(points);
}

bool pdfLayerFaded(const Page *page, int index)
{
    const Layer *l = &page->layers.at[index];
    return !l->hidden && l->opacity > 0 && l->opacity < 100 &&
           inkLayerHasItems(page, index, (InkBox){-INK_COORD_MAX * 2, -INK_COORD_MAX * 2, INK_COORD_MAX * 2,
                                                  INK_COORD_MAX * 2});
}

void pdfLayerContent(Buf *b, PdfGlyphs *glyphs, const Page *page, int index)
{
    int32_t id = page->layers.at[index].id;
    for (int i = 0; i < page->item_count; i++) {
        const InkItem *item = &page->items[i];
        if (item->layer != id || !pageShows(item) || item->count < 1)
            continue;
        if (item->kind == INK_TEXT)
            text(b, glyphs, item);
        else if (item->kind == INK_PIXELS)
            cells(b, item);
        else
            stroke(b, item);
    }
}

void pdfPageContent(Buf *b, PdfGlyphs *glyphs, const Page *page)
{
    // Page units (1/64 pt) with y down, as the ink's.
    bufPrintf(b, "q 0.015625 0 0 -0.015625 0 %.4f cm\n", page->h / 64.0);
    paper(b, page);
    for (int k = 0; k < page->layers.count; k++) {
        const Layer *l = &page->layers.at[k];
        if (pdfLayerFaded(page, k))
            bufPrintf(b, "q /L%d gs /X%d Do Q\n", k, k);  // A group (pdf.c), so its own crossings don't show.
        else if (!l->hidden && l->opacity > 0)
            pdfLayerContent(b, glyphs, page, k);
    }
    bufAdd(b, "Q\n", 2);
}
