// SPDX-License-Identifier: AGPL-3.0-or-later
// Times, for a test copy only: off unless the file measure.txt is in
// KaiCanvas' folder when it starts. They're kept in memory and written, only
// as numbers, to measure-results-01.txt (02...) there, when a page or a notebook is left and at the end.
//
// Each line's first number says what it is:
//   1 <strokes on the page, in hundreds> <doing: 0 nothing, 1 drawing, 2 moving the page> <screen height> <frames>
//     <between frames, us: average, worst> <frames over 16700 us, over 20000 us>
//     <work of the CPU, us: average, worst> <over 16700 us>
//     <tiles made> <most missing at once> <tiles in memory> <their KB>
//   2 <fsync: how many> <average us> <worst us> <over 16700 us> <over 100000 us>
//   3 the same, of whole commits
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MEASURE_SWITCH "measure.txt"
#define MEASURE_RESULTS "measure-results-%02d.txt"  // A number not used yet, each time it starts.

typedef struct {
    int strokes;       // Shown on the page.
    int doing;         // 0 nothing, 1 drawing, 2 moving the page.
    int height;        // The screen's, pixels.
    uint64_t between_us, work_us;
    int tiles_made, tiles_missing, tiles_kept, tiles_kb;
} MeasureFrame;

void measureStart(const char *folder);
bool measureOn(void);
void measureFrame(const MeasureFrame *f);
// From any thread.
void measureSync(uint64_t us);
void measureCommit(uint64_t us);
// The results so far, to the file. The frames right after don't count: writing is what makes them long.
void measureWrite(void);
uint64_t measureNowUs(void);
