// SPDX-License-Identifier: AGPL-3.0-or-later
#include "measure.h"

#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "applog.h"
#include "fileio.h"

#define GROUPS_MAX 48
#define FRAME_US 16700
#define MISSED_US 20000
#define SLOW_US 100000
#define SKIP_FRAMES 10
#define OUT_MAX 8192
#define PATH_LIMIT 640
#define RUNS_MAX 99

typedef struct {
    int strokes, doing, height;  // What it's of.
    uint64_t frames, between_sum, between_worst, over_frame, over_missed;
    uint64_t work_sum, work_worst, work_over;
    uint64_t tiles_made;
    int missing_most, kept_most, kb_most;
} Group;

typedef struct {
    uint64_t count, sum, worst, over_frame, over_slow;
} Times;

static bool g_on;
static char g_path[PATH_LIMIT];
static Group g_groups[GROUPS_MAX];  // The app's thread only.
static int g_group_count, g_skip;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static Times g_sync, g_commit;      // Under g_lock.

uint64_t measureNowUs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}

void measureStart(const char *folder)
{
    char path[PATH_LIMIT];
    snprintf(path, sizeof(path), "%s/" MEASURE_SWITCH, folder);
    g_on = fileExists(path);
    for (int i = 1; g_on && i <= RUNS_MAX; i++) {
        snprintf(g_path, sizeof(g_path), "%s/" MEASURE_RESULTS, folder, i);
        if (!fileExists(g_path))
            break;
    }
    memset(g_groups, 0, sizeof(g_groups));
    g_group_count = g_skip = 0;
    g_sync = g_commit = (Times){0};
}

bool measureOn(void)
{
    return g_on;
}

static Group *groupOf(const MeasureFrame *f)
{
    int hundreds = f->strokes / 100;
    for (int i = 0; i < g_group_count; i++) {
        Group *g = &g_groups[i];
        if (g->strokes == hundreds && g->doing == f->doing && g->height == f->height)
            return g;
    }
    if (g_group_count == GROUPS_MAX)
        return NULL;
    g_groups[g_group_count] = (Group){.strokes = hundreds, .doing = f->doing, .height = f->height};
    return &g_groups[g_group_count++];
}

static void keepWorst(uint64_t *worst, uint64_t v)
{
    if (v > *worst)
        *worst = v;
}

static void keepMost(int *most, int v)
{
    if (v > *most)
        *most = v;
}

void measureFrame(const MeasureFrame *f)
{
    if (!g_on)
        return;
    if (g_skip > 0) {
        g_skip--;
        return;
    }
    Group *g = groupOf(f);
    if (!g)
        return;
    g->frames++;
    g->between_sum += f->between_us;
    keepWorst(&g->between_worst, f->between_us);
    g->over_frame += f->between_us > FRAME_US;
    g->over_missed += f->between_us > MISSED_US;
    g->work_sum += f->work_us;
    keepWorst(&g->work_worst, f->work_us);
    g->work_over += f->work_us > FRAME_US;
    g->tiles_made += (uint64_t)f->tiles_made;
    keepMost(&g->missing_most, f->tiles_missing);
    keepMost(&g->kept_most, f->tiles_kept);
    keepMost(&g->kb_most, f->tiles_kb);
}

static void addTime(Times *t, uint64_t us)
{
    if (!g_on)
        return;
    pthread_mutex_lock(&g_lock);
    t->count++;
    t->sum += us;
    keepWorst(&t->worst, us);
    t->over_frame += us > FRAME_US;
    t->over_slow += us > SLOW_US;
    pthread_mutex_unlock(&g_lock);
}

void measureSync(uint64_t us)
{
    addTime(&g_sync, us);
}

void measureCommit(uint64_t us)
{
    addTime(&g_commit, us);
}

static int groupLine(const Group *g, char *out, size_t size)
{
    uint64_t n = g->frames ? g->frames : 1;
    return snprintf(out, size,
                    "1 %d %d %d %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64
                    " %" PRIu64 " %" PRIu64 " %d %d %d\n",
                    g->strokes, g->doing, g->height, g->frames, g->between_sum / n, g->between_worst, g->over_frame,
                    g->over_missed, g->work_sum / n, g->work_worst, g->work_over, g->tiles_made, g->missing_most,
                    g->kept_most, g->kb_most);
}

static int timesLine(int kind, const Times *t, char *out, size_t size)
{
    return snprintf(out, size, "%d %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 "\n", kind, t->count,
                    t->count ? t->sum / t->count : 0, t->worst, t->over_frame, t->over_slow);
}

void measureWrite(void)
{
    if (!g_on)
        return;
    char out[OUT_MAX];
    size_t n = 0;
    for (int i = 0; i < g_group_count && n + 300 < sizeof(out); i++)
        n += (size_t)groupLine(&g_groups[i], out + n, sizeof(out) - n);
    pthread_mutex_lock(&g_lock);
    Times sync = g_sync, commit = g_commit;
    pthread_mutex_unlock(&g_lock);
    n += (size_t)timesLine(2, &sync, out + n, sizeof(out) - n);
    n += (size_t)timesLine(3, &commit, out + n, sizeof(out) - n);
    if (!fileReplace(g_path, out, n))
        appLog("measure: the results couldn't be written");
    g_skip = SKIP_FRAMES;
}
