// SPDX-License-Identifier: AGPL-3.0-or-later
// The eraser that cuts: what's left of a stroke after the eraser's path goes
// over it, as new strokes. Where a segment of the stroke is near the path its
// points are spread closer first, so even a long straight line is cut where
// the eraser passed and nowhere else.
#pragma once

#include "ink.h"

#define INK_CUT_UNTOUCHED (-1)
#define INK_CUT_NO_MEMORY (-2)

// The pieces of item (a stroke) outside the path (points, as the eraser went) of radius: at most max into
// out, each with its own points, the item's kind, color and width, id 0 (free them with inkItemFree).
// Returns how many (0: all of it is erased), INK_CUT_UNTOUCHED, or INK_CUT_NO_MEMORY.
int inkCut(const InkItem *item, const InkPoint *path, int path_count, float radius, InkItem *out, int max);
