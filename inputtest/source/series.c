// SPDX-License-Identifier: AGPL-3.0-or-later
#include "series.h"

#include <stdlib.h>

bool seriesInit(Series *s)
{
    *s = (Series){0};
    s->values = malloc(SERIES_MAX * sizeof(*s->values));
    return s->values != NULL;
}

void seriesFree(Series *s)
{
    free(s->values);
    *s = (Series){0};
}

void seriesAdd(Series *s, uint64_t v)
{
    if (s->seen == 0 || v < s->min)
        s->min = v;
    if (v > s->max)
        s->max = v;
    s->sum += v;
    s->seen++;
    if (s->values && s->count < SERIES_MAX)
        s->values[s->count++] = v;
}

uint64_t seriesAverage(const Series *s)
{
    return s->seen ? s->sum / s->seen : 0;
}

static int compare(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

uint64_t seriesPercentile(Series *s, int percent)
{
    if (s->count == 0)
        return 0;
    qsort(s->values, s->count, sizeof(*s->values), compare);
    size_t i = (s->count * (size_t)percent + 99) / 100;
    return s->values[i == 0 ? 0 : i - 1];
}
