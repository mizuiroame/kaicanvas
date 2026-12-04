// SPDX-License-Identifier: AGPL-3.0-or-later
#include <stdio.h>

#include "inkview.h"
#include "lang.h"
#include "pixel.h"

#define LINE_COLOR 0xD3DBE6u
#define DOT_COLOR 0xB4BFCEu
#define LINE_RADIUS 20        // 0.31 pt: a thin line.
#define DOT_RADIUS 48
#define RULED_STEP INK_PT(22)
#define RULED_TOP INK_PT(66)  // The first line, below the title's room.
#define GRID_STEP INK_PT(14)

typedef struct {
    InkPoint *out;
    int max, count;
} Pieces;

static void piece(Pieces *p, int x0, int y0, int x1, int y1, int r)
{
    if (p->count + 2 > p->max)
        return;
    p->out[p->count++] = (InkPoint){x0, y0, (uint16_t)r};
    p->out[p->count++] = (InkPoint){x1, y1, (uint16_t)r};
}

// The first of start, start + step, ... that isn't before from.
static int firstStep(int from, int start, int step)
{
    return from <= start ? start : start + (from - start + step - 1) / step * step;
}

static void ruled(Pieces *p, const Page *page, InkBox b)
{
    for (int y = firstStep(b.y0, RULED_TOP, RULED_STEP); y < b.y1; y += RULED_STEP)
        piece(p, 0, y, page->w, y, LINE_RADIUS);
}

static void grid(Pieces *p, const Page *page, InkBox b)
{
    for (int y = firstStep(b.y0, GRID_STEP, GRID_STEP); y < b.y1; y += GRID_STEP)
        piece(p, 0, y, page->w, y, LINE_RADIUS);
    for (int x = firstStep(b.x0, GRID_STEP, GRID_STEP); x < b.x1; x += GRID_STEP)
        piece(p, x, 0, x, page->h, LINE_RADIUS);
}

static void dots(Pieces *p, InkBox b)
{
    for (int y = firstStep(b.y0, GRID_STEP, GRID_STEP); y < b.y1; y += GRID_STEP)
        for (int x = firstStep(b.x0, GRID_STEP, GRID_STEP); x < b.x1; x += GRID_STEP)
            piece(p, x, y, x, y, DOT_RADIUS);
}

// The cells' edges.
static void pixelGrid(Pieces *p, const Page *page, InkBox b)
{
    int side = pixelSide(page), w = side * pixelColumns(page), h = side * pixelRows(page);
    for (int y = firstStep(b.y0, 0, side); y < b.y1 && y <= h; y += side)
        piece(p, 0, y, w, y, LINE_RADIUS);
    for (int x = firstStep(b.x0, 0, side); x < b.x1 && x <= w; x += side)
        piece(p, x, 0, x, h, LINE_RADIUS);
}

int paperPoints(const Page *page, InkBox box, InkPoint *out, int max, uint32_t *color)
{
    Pieces p = {out, max, 0};
    *color = page->paper == PAPER_DOTS ? DOT_COLOR : LINE_COLOR;
    if (page->guides_hidden)
        return 0;
    InkBox b = {box.x0 - DOT_RADIUS, box.y0 - DOT_RADIUS, box.x1 + DOT_RADIUS, box.y1 + DOT_RADIUS};
    b.x1 = b.x1 < page->w ? b.x1 : page->w;
    b.y1 = b.y1 < page->h ? b.y1 : page->h;
    if (page->paper == PAPER_RULED)
        ruled(&p, page, b);
    else if (page->paper == PAPER_GRID)
        grid(&p, page, b);
    else if (page->paper == PAPER_DOTS)
        dots(&p, b);
    else if (pixelSide(page))
        pixelGrid(&p, page, b);
    return p.count;
}

const char *paperName(Paper paper)
{
    static const char *const NAMES[PAPER_PX8] = {N_("Blank"), N_("Ruled"), N_("Grid"), N_("Dots"),
                                                 N_("Pixels, 8 across"), N_("Pixels, 16 across"),
                                                 N_("Pixels, 32 across"), N_("Pixels, 64 across")};
    if (pixelCellPixels(paper))
        return N_("Pixels, cells of %d px");
    return NAMES[paper >= 0 && paper < PAPER_PX8 ? (int)paper : 0];
}

void paperTitle(Paper paper, char *out, size_t size)
{
    int px = pixelCellPixels(paper);
    if (px)
        snprintf(out, size, T("Pixels, cells of %d px"), px);
    else
        snprintf(out, size, "%s", T(paperName(paper)));
}
