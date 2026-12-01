// SPDX-License-Identifier: AGPL-3.0-or-later
// What the Joy-Cons' mouse samples mean. Pure: mouse_switch.c feeds it on the
// console, the tests with made-up samples. Every sample is used, not their sum, so curves stay
// curves. A Joy-Con in the hand also gives samples: only those whose sensor followed a surface move anything, and its
// clicks count only while it's on one. Two Joy-Cons: the one that last did something is followed.
#pragma once

#include <stddef.h>

#include "app_pad.h"
#include "mouse.h"
#include "touchring.h"

#define MOUSE_DEVICES 4
#define MOUSE_HISTORY 16                  // Samples kept by the service for each.
#define MOUSE_TRACKED (1u << 1)           // raw.flags: the sensor followed the movement.
#define MOUSE_OFF_TABLE_NS 2000000000ull  // This long without following any: it isn't on the table (it may just be still before).

typedef struct {
    uint64_t number;
    int dx, dy, wheel;
    uint32_t buttons, flags;
} MouseRaw;

typedef struct {
    uint64_t handle;
    uint32_t side;
    bool seen;             // In this read.
    bool on_table;
    uint64_t tracked_ns;   // When it last followed a surface.
    SampleRing ring;
    uint32_t raw_buttons;  // As they came,
    uint32_t buttons;      // and the ones pressed while on the table.
    MouseSample fresh[MOUSE_HISTORY];
    int fresh_count;
    bool active;           // It did something in this read.
} MouseDevice;

typedef struct {
    MouseDevice devices[MOUSE_DEVICES];
    int count;
    uint64_t followed;     // The handle, 0 none.
    uint32_t sent;         // The buttons last given out.
} MouseCore;

void mouseCoreReset(MouseCore *m);
// A read: Begin, Feed once per Joy-Con found (its samples newest first), End.
void mouseCoreBegin(MouseCore *m);
void mouseCoreFeed(MouseCore *m, uint64_t handle, uint32_t side, const MouseRaw *raw, size_t count, uint64_t now_ns);
int mouseCoreEnd(MouseCore *m, uint64_t now_ns, MouseSample *out);
uint32_t mouseCoreSides(const MouseCore *m);
// Takes out of the pad's input what the Joy-Cons on a surface give as a mouse: L and ZL, or R and ZR, and their stick.
PadInput mousePad(PadInput pad, uint32_t sides);
