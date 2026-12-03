// SPDX-License-Identifier: AGPL-3.0-or-later
// The lasso's geometry: what a closed path drawn around goes around, the view
// that shows items moved and scaled before they are, and a move kept on a
// pixel paper's cells. Pure: the app's side is app_lasso.c.
#pragma once

#include "ink.h"
#include "inkview.h"

// True if the lasso (points, closed from the last back to the first) goes around the item: most of a stroke's
// points (or cells), or the middle of a text's or a picture's box.
bool lassoHolds(const InkPoint *lasso, int count, const InkItem *item);
// The view that shows items scaled by scale around (ox, oy) and then moved by (dx, dy), units.
InkView lassoView(InkView view, float ox, float oy, float scale, float dx, float dy);
// A move of box by (*dx, *dy) on cells of side units: made whole cells, and kept inside the cells' area
// (0, 0 to w, h). Nothing changes with side 0.
void lassoSnap(InkBox box, int side, int w, int h, float *dx, float *dy);
