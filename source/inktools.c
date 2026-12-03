// SPDX-License-Identifier: AGPL-3.0-or-later
#include "inktools.h"

#include "ink.h"
#include "lang.h"

static const uint32_t PEN_COLORS[TOOL_COLORS] = {0x1B1B1F, 0x1F4FD8, 0xD92D2D, 0x1E8A3E,
                                                 0xF07F13, 0x7A3FD1, 0x7B4B2A, 0x7A7F87};
static const uint32_t MARKER_COLORS[TOOL_COLORS] = {0xFFE94A, 0x9FF08A, 0x8FE9FF, 0xFFA6D6,
                                                    0xFFC46B, 0xD3B8FF, 0xFF9E94, 0xD9DCE2};
static const int PEN_WIDTHS[TOOL_WIDTHS] = {INK_PT(0.75), INK_PT(1.0), INK_PT(1.5), INK_PT(2.25),
                                            INK_PT(3.5),  INK_PT(5.0), INK_PT(8.0), INK_PT(14.0)};
static const int MARKER_WIDTHS[TOOL_WIDTHS] = {INK_PT(6), INK_PT(9), INK_PT(12), INK_PT(16),
                                               INK_PT(20), INK_PT(26), INK_PT(34), INK_PT(48)};
static const int ERASER_WIDTHS[TOOL_WIDTHS] = {INK_PT(4), INK_PT(8), INK_PT(12), INK_PT(18),
                                               INK_PT(26), INK_PT(36), INK_PT(48), INK_PT(64)};

static const int TEXT_SIZES[TOOL_WIDTHS] = {INK_PT(10), INK_PT(12), INK_PT(14), INK_PT(18),
                                            INK_PT(24), INK_PT(32), INK_PT(48), INK_PT(72)};

static uint32_t g_custom[2][TOOL_COLORS];  // As toolSetCustom: the palette now.

static int inRange(int i, int count)
{
    return i < 0 ? 0 : i >= count ? count - 1 : i;
}

const char *toolName(Tool tool)
{
    static const char *const NAMES[TOOL_COUNT] = {N_("Pen"), N_("Highlighter"), N_("Eraser"), N_("Hand"),
                                                             N_("Text"), N_("Shapes"), N_("Lasso")};
    return NAMES[inRange((int)tool, TOOL_COUNT)];
}

uint32_t toolColor(Tool tool, int index)
{
    int i = inRange(index, TOOL_COLORS);
    if (toolIsCustom(tool, i))
        return g_custom[tool == TOOL_MARKER][i] & 0xFFFFFF;
    return (tool == TOOL_MARKER ? MARKER_COLORS : PEN_COLORS)[i];
}

void toolSetCustom(bool marker, int index, int value)
{
    g_custom[marker][inRange(index, TOOL_COLORS)] = (uint32_t)value & TOOL_CUSTOM ? (uint32_t)value : 0;
}

bool toolIsCustom(Tool tool, int index)
{
    return g_custom[tool == TOOL_MARKER][inRange(index, TOOL_COLORS)] & TOOL_CUSTOM;
}

int toolWidth(Tool tool, int index)
{
    const int *widths = tool == TOOL_MARKER   ? MARKER_WIDTHS
                        : tool == TOOL_ERASER ? ERASER_WIDTHS
                        : tool == TOOL_TEXT   ? TEXT_SIZES
                                              : PEN_WIDTHS;
    return widths[inRange(index, TOOL_WIDTHS)];
}
