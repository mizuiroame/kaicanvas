// SPDX-License-Identifier: AGPL-3.0-or-later
// Recorded input (.ktrace), to play the same drawing again: a text line per
// sample, after a first line "ktrace 1". Lines that begin with # are comments.
//   touch <us> <count> [<id> <x> <y> <diameter>]...
//   mouse <us> <dx> <dy> <wheel> <buttons> <tracking>
//   stick <us> <left x> <left y> <right x> <right y> <buttons>
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KTRACE_TOUCHES 16
#define KTRACE_LINE_MAX 1024

typedef struct {
    uint32_t id;
    float x, y, diameter;
} KTraceTouch;

typedef struct {
    enum { KTRACE_TOUCH, KTRACE_MOUSE, KTRACE_STICK } kind;
    uint64_t us;
    KTraceTouch touches[KTRACE_TOUCHES];
    int count;
    int values[4];     // mouse: dx, dy, wheel. stick: the four axes.
    uint32_t buttons;  // mouse and stick.
    bool tracking;     // mouse.
} KTraceEvent;

typedef struct {
    KTraceEvent *events;
    int count;
} KTrace;

// False (nothing to free) if the text isn't a trace; times must not go back.
bool ktraceParse(const char *text, size_t size, KTrace *out);
void ktraceFree(KTrace *t);
// One event as its line, with the line break. Returns its length, 0 if it doesn't fit.
size_t ktraceLine(const KTraceEvent *e, char *out, size_t size);
