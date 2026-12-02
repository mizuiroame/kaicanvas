// SPDX-License-Identifier: AGPL-3.0-or-later
// The Shapes tool's shapes, as the points of an ordinary pen stroke (so any
// notebook, of any format, keeps them): a line, a rectangle, an ellipse in
// the box dragged, and an arrow from where the drag began to where it ended.
#pragma once

#include "ink.h"

typedef enum { SHAPE_LINE, SHAPE_RECTANGLE, SHAPE_ELLIPSE, SHAPE_ARROW, SHAPE_COUNT } ShapeKind;

#define SHAPE_POINTS_MAX 97  // An ellipse's: 96 sides, closed.

// The points of the shape dragged from (x0, y0) to (x1, y1), units, each of radius r, into out
// (SHAPE_POINTS_MAX long). Returns how many.
int shapePoints(ShapeKind kind, float x0, float y0, float x1, float y1, int r, InkPoint *out);
// Its name in English (shown with T()).
const char *shapeName(ShapeKind kind);
