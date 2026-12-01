// SPDX-License-Identifier: AGPL-3.0-or-later
// KaiCanvas input test: three measurements, each made only when the owner
// presses A on it. Nothing is called at the start besides the text console and
// the buttons, which every homebrew uses.
#pragma once

#include <stdbool.h>
#include <switch.h>

typedef enum { KEY_NONE, KEY_A, KEY_B, KEY_EXIT } Key;

// Prints on the screen; report() also adds the text to results.txt.
void say(const char *format, ...) __attribute__((format(printf, 1, 2)));
void report(const char *format, ...) __attribute__((format(printf, 1, 2)));
// The next frame, and what was pressed (KEY_EXIT: + or the console closes the app).
Key nextFrame(void);
// Moves the text cursor to a line and clears from there down.
void goToLine(int line);
void clearScreen(const char *title);
// "Saved", and waits for B (or +).
Key waitForBack(void);
const char *testFolder(void);
double nowSeconds(void);

// Shows what a step is about to call and waits: KEY_A to start it, KEY_B to go back with nothing called.
Key confirmStep(const char *title, const char *const *lines, int count);

// Each returns KEY_EXIT when the test is to be closed.
Key touchStep(void);
Key mouseStep(void);
Key sdStep(void);
