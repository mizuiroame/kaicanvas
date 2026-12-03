// SPDX-License-Identifier: AGPL-3.0-or-later
// Symmetry, as in pixel-art editors: each stroke, shape or cell drawn again
// across a vertical axis, a horizontal one, or both (then 3 copies).
#pragma once

#include "ink.h"

typedef enum { SYMMETRY_OFF, SYMMETRY_VERTICAL, SYMMETRY_HORIZONTAL, SYMMETRY_BOTH, SYMMETRY_COUNT } Symmetry;

#define SYMMETRY_COPIES_MAX 3

// The mirrors of this mode: each 1 (across the vertical axis: x changes), 2 (across the horizontal one) or 3 (both).
// Returns how many (0 when off).
int symmetryMirrors(Symmetry mode, int out[SYMMETRY_COPIES_MAX]);
// in mirrored: x' = 2 * ax - x for mirror & 1, y' = 2 * ay - y for mirror & 2. Radii stay.
void symmetryMirror(const InkPoint *in, int count, int mirror, int32_t ax, int32_t ay, InkPoint *out);
const char *symmetryName(Symmetry mode);  // In English, for T().
