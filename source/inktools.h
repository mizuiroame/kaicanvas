// SPDX-License-Identifier: AGPL-3.0-or-later
// The tools, and the colors and widths they come in.
#pragma once

#include <stdint.h>

// Kept in settings.txt by number: new ones go last.
typedef enum { TOOL_PEN, TOOL_MARKER, TOOL_ERASER, TOOL_HAND, TOOL_TEXT, TOOL_SHAPE, TOOL_COUNT } Tool;

#define TOOL_COLORS 8
#define TOOL_WIDTHS 8

const char *toolName(Tool tool);  // In English, for T().
// A color of the pen's (and the text's and shapes') or the highlighter's, 0xRRGGBB.
uint32_t toolColor(Tool tool, int index);
// Units: a stroke's width; the eraser's, across; a text's size.
int toolWidth(Tool tool, int index);
