// SPDX-License-Identifier: AGPL-3.0-or-later
// A list of measurements and what's said of it. Pure: tested on the PC.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SERIES_MAX 20000

typedef struct {
    uint64_t *values;  // SERIES_MAX of them, made by seriesInit.
    size_t count;      // Kept in values (the first SERIES_MAX).
    uint64_t seen, min, max, sum;
} Series;

bool seriesInit(Series *s);
void seriesFree(Series *s);
void seriesAdd(Series *s, uint64_t v);
uint64_t seriesAverage(const Series *s);
// The value that percent of them don't go over. It sorts the list.
uint64_t seriesPercentile(Series *s, int percent);
