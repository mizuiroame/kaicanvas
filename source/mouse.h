// SPDX-License-Identifier: AGPL-3.0-or-later
// The Joy-Con 2 as a mouse. mouse_switch.c reads it on the console (libounce's
// Nmouse); the host tests have a simulated one. Nothing is called until the
// app asks for mouseInit, which it only does with the setting on (app_mouse.c).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MOUSE_SAMPLES 64
#define MOUSE_DRAW 1u  // buttons: the one that draws and taps.
#define MOUSE_LEFT 1u  // Sides: the left Joy-Con, the right one.
#define MOUSE_RIGHT 2u

typedef struct {
    float dx, dy;      // Layout pixels.
    float wheel;       // Up positive.
    uint32_t buttons;
} MouseSample;

// False, with nothing left behind, if it couldn't be started.
bool mouseInit(void);
void mouseExit(void);
// The samples since the last call, oldest first: up to MOUSE_SAMPLES; how many.
int mouseRead(MouseSample *out, uint64_t now_ns);
// The Joy-Cons that are on a surface now (MOUSE_LEFT, MOUSE_RIGHT): their clicks aren't buttons.
uint32_t mouseSides(void);
