// SPDX-License-Identifier: AGPL-3.0-or-later
// The tools, and the colors and widths they come in.
#pragma once

#include <stdint.h>

typedef enum { TOOL_PEN, TOOL_MARKER, TOOL_ERASER, TOOL_HAND, TOOL_COUNT } Tool;

#define TOOL_COLORS 8
#define TOOL_WIDTHS 8

const char *toolName(Tool tool);  // In English, for T().
// A color of the pen's or the highlighter's, 0xRRGGBB.
uint32_t toolColor(Tool tool, int index);
// Units: a stroke's width; the eraser's, across.
int toolWidth(Tool tool, int index);
