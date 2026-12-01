// SPDX-License-Identifier: AGPL-3.0-or-later
// The Joy-Con 2 as a mouse, behind an interface. OFF: mouse_off.c is the only
// implementation, and it gives nothing. The console's (libounce's Nmouse) waits for what the input
// test measures: how many samples per second, which flags mean "on the table", which buttons come.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MOUSE_SAMPLES 32
#define MOUSE_DRAW 1u  // buttons: the one that draws.

typedef struct {
    float dx, dy;      // Layout pixels.
    float wheel;       // Up positive.
    uint32_t buttons;
    bool tracking;     // The sensor follows a surface: in the air, the sample moves nothing.
} MouseSample;

bool mouseInit(void);
void mouseExit(void);
// The samples since the last call, oldest first: up to MOUSE_SAMPLES; how many.
int mouseRead(MouseSample *out);
