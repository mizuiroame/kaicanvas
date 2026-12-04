// SPDX-License-Identifier: AGPL-3.0-or-later
// A new notebook's page size: any width and height in pixels of the page's
// picture (2 a point, export.h), and the formats suggested for it. Pure.
#pragma once

#include <stdbool.h>

#include "page.h"
#include "pixel.h"

// Limits, in pixels of the page's picture. 144 (72 pt) is the smallest page every KaiCanvas reads (PAGE_SIZE_MIN),
// so no format is needed; 2048 is the longest side a picture is saved at without being made smaller
// (EXPORT_SIDE_MAX): saving the largest page as a picture takes about 32 MB while it's made (docs/menus.md).
#define PAGE_PX_MIN 144
#define PAGE_PX_MAX 2048
#define PAGE_PX_STEP 10  // The d-pad's step on a page without cells; with cells, a cell.

typedef struct {
    const char *name;  // English, for T().
    int w, h;          // Units.
    int cell;          // Pixel art: the cells' side in pixels (its paper); 0 keeps the paper chosen.
} PageFormat;

int pageFormatCount(void);
const PageFormat *pageFormatAt(int index);
// The format that is this size (and, for pixel art, this paper); -1 if none: a size of one's own.
int pageFormatOf(int w, int h, Paper paper);
// The next format (step 1) or the one before (-1), from index (-1: from none).
int pageFormatStep(int index, int step);

// Units and pixels of the page's picture.
int pagePx(int units);
int pageUnits(int px);
int pageClampPx(int px);
// A side stepped by the d-pad: to the next multiple of by (step 1) or the one before (-1), within the limits.
int pageStepPx(int px, int step, int by);

// A new page's size, as the New notebook panel changes it (units).
typedef struct {
    int w, h;
    bool keep;               // Keep the proportion: changing one side changes the other.
    int ratio_w, ratio_h;    // The proportion kept.
} PageSizeEdit;

// Its proportion is the one it has now.
void pageSizeTakeRatio(PageSizeEdit *e);
// The width (or the height) becomes px pixels, within the limits; the other side follows if it keeps the
// proportion (both kept within the limits, as near the proportion as they allow).
void pageSizeSetSide(PageSizeEdit *e, bool width, int px);
// A side stepped by the d-pad (pageStepPx).
void pageSizeStepSide(PageSizeEdit *e, bool width, int step, int by);
