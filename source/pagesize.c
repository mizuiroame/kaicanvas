// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pagesize.h"

#include "lang.h"

// The screen first (the default), then the usual shapes, paper, and pixel art (cells of a size in pixels).
static const PageFormat FORMATS[] = {
    {N_("Screen 16:9"), INK_PT(960), INK_PT(540), 0},
    {N_("Screen 4:3"), INK_PT(720), INK_PT(540), 0},
    {N_("Square 1:1"), INK_PT(540), INK_PT(540), 0},
    {N_("Phone 9:16"), INK_PT(540), INK_PT(960), 0},
    {N_("A4"), INK_PT(595.28), INK_PT(841.89), 0},
    {N_("Letter"), INK_PT(612), INK_PT(792), 0},
    {N_("Pixel art 16 x 16"), 256 * PIXEL_UNITS_PER_PX, 256 * PIXEL_UNITS_PER_PX, 16},
    {N_("Pixel art 32 x 32"), 512 * PIXEL_UNITS_PER_PX, 512 * PIXEL_UNITS_PER_PX, 16},
    {N_("Pixel art 64 x 64"), 1024 * PIXEL_UNITS_PER_PX, 1024 * PIXEL_UNITS_PER_PX, 16},
    {N_("Pixel art 128 x 128"), 1024 * PIXEL_UNITS_PER_PX, 1024 * PIXEL_UNITS_PER_PX, 8},
    {N_("Pixel art 160 x 144"), 1280 * PIXEL_UNITS_PER_PX, 1152 * PIXEL_UNITS_PER_PX, 8},
};
#define FORMAT_COUNT ((int)(sizeof(FORMATS) / sizeof(FORMATS[0])))

int pageFormatCount(void)
{
    return FORMAT_COUNT;
}

const PageFormat *pageFormatAt(int index)
{
    return &FORMATS[index >= 0 && index < FORMAT_COUNT ? index : 0];
}

int pageFormatOf(int w, int h, Paper paper)
{
    for (int i = 0; i < FORMAT_COUNT; i++) {
        const PageFormat *f = &FORMATS[i];
        if (f->w == w && f->h == h && (!f->cell || pixelCellPixels(paper) == f->cell))
            return i;
    }
    return -1;
}

int pageFormatStep(int index, int step)
{
    if (index < 0)
        return step > 0 ? 0 : FORMAT_COUNT - 1;
    return ((index + step) % FORMAT_COUNT + FORMAT_COUNT) % FORMAT_COUNT;
}

int pagePx(int units)
{
    return (units + PIXEL_UNITS_PER_PX / 2) / PIXEL_UNITS_PER_PX;
}

int pageUnits(int px)
{
    return px * PIXEL_UNITS_PER_PX;
}

int pageClampPx(int px)
{
    return px < PAGE_PX_MIN ? PAGE_PX_MIN : px > PAGE_PX_MAX ? PAGE_PX_MAX : px;
}

int pageStepPx(int px, int step, int by)
{
    by = by > 0 ? by : 1;
    int next = step > 0 ? (px / by + 1) * by : ((px + by - 1) / by - 1) * by;
    return pageClampPx(next);
}

void pageSizeTakeRatio(PageSizeEdit *e)
{
    e->ratio_w = e->w;
    e->ratio_h = e->h;
}

// The other side for this one, at the proportion kept (rounded to a pixel).
static int follow(int px, int from, int to)
{
    return from > 0 ? (int)(((long long)px * to + from / 2) / from) : px;
}

void pageSizeSetSide(PageSizeEdit *e, bool width, int px)
{
    int side = pageClampPx(px);
    if (!e->keep || e->ratio_w <= 0 || e->ratio_h <= 0) {
        *(width ? &e->w : &e->h) = pageUnits(side);
        return;
    }
    int rw = width ? e->ratio_w : e->ratio_h, rh = width ? e->ratio_h : e->ratio_w;
    int other = follow(side, rw, rh);
    if (other != pageClampPx(other)) {  // The other side would pass a limit: it stops there, and this one follows.
        other = pageClampPx(other);
        side = pageClampPx(follow(other, rh, rw));
    }
    e->w = pageUnits(width ? side : other);
    e->h = pageUnits(width ? other : side);
}

void pageSizeStepSide(PageSizeEdit *e, bool width, int step, int by)
{
    pageSizeSetSide(e, width, pageStepPx(pagePx(width ? e->w : e->h), step, by));
}
