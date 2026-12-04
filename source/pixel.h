// SPDX-License-Identifier: AGPL-3.0-or-later
// Pixel art: a paper of square cells (8, 16, 32 or 64 across the page, or 8,
// 12, 16 or 24 pixels wide in the page's picture: export.h), and
// items of whole cells. A cell is kept as a point at its middle whose radius
// is half its side, so the cells' box is the points' box; it's drawn as a
// square with sharp edges at any zoom.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "inkview.h"

#define PIXEL_CELLS_MAX 8192  // Of one item: a longer stroke goes on as another.
#define PIXEL_UNITS_PER_PX (INK_PT(1) / 2)  // A pixel of the page's picture (2 a point, export.h's EXPORT_SCALE).
// Cells of any size: PAPER_CELLS_BASE + their side in pixels, from PIXEL_CELL_MIN to PIXEL_CELL_MAX (format 6, as
// PAPER_PX8 to PAPER_PX24, which are still the papers of 8, 12, 16 and 24 pixels).
#define PAPER_CELLS_BASE 256
#define PIXEL_CELL_MIN 4
#define PIXEL_CELL_MAX 256

// The paper of cells of px pixels (within the limits): PAPER_PX8 to PAPER_PX24 for theirs.
Paper paperCells(int px);
// A paper KaiCanvas knows (a saved number may be anything).
bool paperValid(long long value);
// The next paper (step 1) or the one before (-1) in the list the panels go through: blank, ruled, grid, dots,
// the pixels across, then the cells of 8, 12, 16 and 24 pixels. Cells of another size sit by their size.
Paper paperStep(Paper paper, int step);

// Cells across the page on this paper, if it's chosen so; 0 if it isn't a pixel paper or its cells have a size.
int pixelAcross(Paper paper);
// The side of the cells in the page's picture's pixels, if it's chosen so; 0 otherwise.
int pixelCellPixels(Paper paper);
// The side of the page's cells, units (even); 0 if its paper isn't a pixel paper.
int pixelSide(const Page *page);
// How many cells across and down the page fits whole.
int pixelColumns(const Page *page);
int pixelRows(const Page *page);
// The cell under (x, y), units, as an item's point; false if it's off the page's cells.
bool pixelCellAt(const Page *page, float x, float y, InkPoint *out);
// Adds to cells (count of them, at most max) each cell the segment goes through that isn't there yet, in order.
// Returns the new count.
int pixelLine(const Page *page, float x0, float y0, float x1, float y1, InkPoint *cells, int count, int max);
// The item's cells (an INK_PIXELS item) as a mask of w x h pixels seen through view: 255 in them, 0 out;
// box is where the mask has any (empty if none). Edges are on whole pixels, so cells side by side meet.
void inkPixelsMask(uint8_t *mask, int w, int h, InkView view, const InkItem *item, InkBox *box);
