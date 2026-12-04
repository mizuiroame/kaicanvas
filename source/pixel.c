// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pixel.h"

#include <math.h>
#include <string.h>

int pixelAcross(Paper paper)
{
    switch (paper) {
    case PAPER_PIXEL8:
        return 8;
    case PAPER_PIXEL16:
        return 16;
    case PAPER_PIXEL32:
        return 32;
    case PAPER_PIXEL64:
        return 64;
    default:
        return 0;
    }
}

int pixelCellPixels(Paper paper)
{
    switch (paper) {
    case PAPER_PX8:
        return 8;
    case PAPER_PX12:
        return 12;
    case PAPER_PX16:
        return 16;
    case PAPER_PX24:
        return 24;
    default:
        return paper >= PAPER_CELLS_BASE + PIXEL_CELL_MIN && paper <= PAPER_CELLS_BASE + PIXEL_CELL_MAX
                   ? (int)paper - PAPER_CELLS_BASE
                   : 0;
    }
}

Paper paperCells(int px)
{
    static const Paper FIXED[4] = {PAPER_PX8, PAPER_PX12, PAPER_PX16, PAPER_PX24};
    px = px < PIXEL_CELL_MIN ? PIXEL_CELL_MIN : px > PIXEL_CELL_MAX ? PIXEL_CELL_MAX : px;
    for (int i = 0; i < 4; i++)
        if (pixelCellPixels(FIXED[i]) == px)
            return FIXED[i];
    return (Paper)(PAPER_CELLS_BASE + px);
}

bool paperValid(long long value)
{
    return (value >= 0 && value < PAPER_COUNT) ||
           (value >= PAPER_CELLS_BASE + PIXEL_CELL_MIN && value <= PAPER_CELLS_BASE + PIXEL_CELL_MAX);
}

Paper paperStep(Paper paper, int step)
{
    int px = pixelCellPixels(paper), at = (int)paper;
    if (px && paper >= PAPER_COUNT) {  // Cells of another size: between the fixed ones by size.
        at = PAPER_PX8;
        while (at < PAPER_COUNT && pixelCellPixels((Paper)at) < px)
            at++;
        if (step > 0)
            return (Paper)(at % PAPER_COUNT);
        return (Paper)(at - 1);
    }
    return (Paper)((at + step % PAPER_COUNT + PAPER_COUNT) % PAPER_COUNT);
}

int pixelSide(const Page *page)
{
    int across = pixelAcross(page->paper), px = pixelCellPixels(page->paper);
    int side = across ? page->w / across / 2 * 2 : px * PIXEL_UNITS_PER_PX;
    if (side > page->w || side > page->h)
        return 0;
    return side > 2 * INK_RADIUS_MAX ? 2 * INK_RADIUS_MAX : side;
}

int pixelColumns(const Page *page)
{
    int side = pixelSide(page), across = pixelAcross(page->paper);
    return !side ? 0 : across ? across : page->w / side;
}

int pixelRows(const Page *page)
{
    int side = pixelSide(page);
    return side ? page->h / side : 0;
}

bool pixelCellAt(const Page *page, float x, float y, InkPoint *out)
{
    int side = pixelSide(page);
    if (!side || x < 0 || y < 0)
        return false;
    int col = (int)(x / (float)side), row = (int)(y / (float)side);
    if (col >= pixelColumns(page) || row >= pixelRows(page))
        return false;
    *out = (InkPoint){col * side + side / 2, row * side + side / 2, (uint16_t)(side / 2)};
    return true;
}

static bool has(const InkPoint *cells, int count, InkPoint cell)
{
    for (int i = count - 1; i >= 0; i--)
        if (cells[i].x == cell.x && cells[i].y == cell.y)
            return true;
    return false;
}

int pixelLine(const Page *page, float x0, float y0, float x1, float y1, InkPoint *cells, int count, int max)
{
    int side = pixelSide(page);
    if (!side)
        return count;
    // A step of a quarter cell finds each cell the segment crosses (a corner's cut is a quarter at most).
    float length = hypotf(x1 - x0, y1 - y0);
    int steps = (int)(length / ((float)side / 4.0f)) + 1;
    for (int i = 0; i <= steps && count < max; i++) {
        float t = (float)i / (float)steps;
        InkPoint cell;
        if (pixelCellAt(page, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, &cell) && !has(cells, count, cell))
            cells[count++] = cell;
    }
    return count;
}

static int edge(float unit, float origin, float scale)
{
    return (int)floorf((unit - origin) * scale + 0.5f);
}

static int clampTo(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void inkPixelsMask(uint8_t *mask, int w, int h, InkView view, const InkItem *item, InkBox *box)
{
    *box = inkBoxEmpty();
    for (int i = 0; i < item->count; i++) {
        const InkPoint *p = &item->points[i];
        int x0 = edge((float)(p->x - p->r), view.ox, view.scale), x1 = edge((float)(p->x + p->r), view.ox, view.scale);
        int y0 = edge((float)(p->y - p->r), view.oy, view.scale), y1 = edge((float)(p->y + p->r), view.oy, view.scale);
        x1 = x1 > x0 ? x1 : x0 + 1;  // Never thinner than a pixel.
        y1 = y1 > y0 ? y1 : y0 + 1;
        x0 = clampTo(x0, 0, w), x1 = clampTo(x1, 0, w), y0 = clampTo(y0, 0, h), y1 = clampTo(y1, 0, h);
        if (x1 <= x0 || y1 <= y0)
            continue;
        for (int y = y0; y < y1; y++)
            memset(mask + (size_t)y * w + x0, 255, (size_t)(x1 - x0));
        *box = inkBoxJoin(*box, (InkBox){x0, y0, x1 - 1, y1 - 1});
    }
}
