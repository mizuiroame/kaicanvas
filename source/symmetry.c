// SPDX-License-Identifier: AGPL-3.0-or-later
#include "symmetry.h"

#include "lang.h"

int symmetryMirrors(Symmetry mode, int out[SYMMETRY_COPIES_MAX])
{
    switch (mode) {
    case SYMMETRY_VERTICAL:
        out[0] = 1;
        return 1;
    case SYMMETRY_HORIZONTAL:
        out[0] = 2;
        return 1;
    case SYMMETRY_BOTH:
        out[0] = 1, out[1] = 2, out[2] = 3;
        return 3;
    default:
        return 0;
    }
}

static int32_t across(int32_t v, int32_t axis)
{
    int64_t m = 2 * (int64_t)axis - v;
    return (int32_t)(m < -INK_COORD_MAX ? -INK_COORD_MAX : m > INK_COORD_MAX ? INK_COORD_MAX : m);
}

void symmetryMirror(const InkPoint *in, int count, int mirror, int32_t ax, int32_t ay, InkPoint *out)
{
    for (int i = 0; i < count; i++)
        out[i] = (InkPoint){mirror & 1 ? across(in[i].x, ax) : in[i].x, mirror & 2 ? across(in[i].y, ay) : in[i].y,
                            in[i].r};
}

const char *symmetryName(Symmetry mode)
{
    static const char *const NAMES[SYMMETRY_COUNT] = {N_("Off"), N_("Vertical"), N_("Horizontal"), N_("Both")};
    return NAMES[mode >= 0 && mode < SYMMETRY_COUNT ? (int)mode : 0];
}
