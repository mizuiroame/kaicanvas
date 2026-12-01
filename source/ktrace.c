// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ktrace.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EVENTS_MAX 1000000
#define HEADER "ktrace 1"

static bool parseTouches(const char *p, KTraceEvent *e)
{
    int used = 0;
    if (sscanf(p, "%d%n", &e->count, &used) != 1 || e->count < 0 || e->count > KTRACE_TOUCHES)
        return false;
    for (int i = 0; i < e->count; i++) {
        p += used;
        KTraceTouch *t = &e->touches[i];
        if (sscanf(p, "%" SCNu32 " %f %f %f%n", &t->id, &t->x, &t->y, &t->diameter, &used) != 4)
            return false;
    }
    return true;
}

static bool parseLine(const char *line, KTraceEvent *e)
{
    memset(e, 0, sizeof(*e));
    int used = 0, tracking = 0;
    if (sscanf(line, "touch %" SCNu64 "%n", &e->us, &used) == 1 && used) {
        e->kind = KTRACE_TOUCH;
        return parseTouches(line + used, e);
    }
    if (sscanf(line, "mouse %" SCNu64 " %d %d %d %" SCNu32 " %d", &e->us, &e->values[0], &e->values[1], &e->values[2],
               &e->buttons, &tracking) == 6) {
        e->kind = KTRACE_MOUSE;
        e->tracking = tracking != 0;
        return true;
    }
    e->kind = KTRACE_STICK;
    return sscanf(line, "stick %" SCNu64 " %d %d %d %d %" SCNu32, &e->us, &e->values[0], &e->values[1], &e->values[2],
                  &e->values[3], &e->buttons) == 6;
}

static bool append(KTrace *t, int *capacity, const KTraceEvent *e)
{
    if (t->count >= EVENTS_MAX || (t->count > 0 && e->us < t->events[t->count - 1].us))
        return false;
    if (t->count == *capacity) {
        int grown = *capacity ? *capacity * 2 : 256;
        KTraceEvent *events = realloc(t->events, (size_t)grown * sizeof(*events));
        if (!events)
            return false;
        t->events = events;
        *capacity = grown;
    }
    t->events[t->count++] = *e;
    return true;
}

bool ktraceParse(const char *text, size_t size, KTrace *out)
{
    *out = (KTrace){0};
    int capacity = 0;
    bool header = false, ok = true;
    for (const char *end = text + size; ok && text < end;) {
        const char *eol = memchr(text, '\n', (size_t)(end - text));
        size_t length = eol ? (size_t)(eol - text) : (size_t)(end - text);
        char line[KTRACE_LINE_MAX];
        ok = length < sizeof(line);
        snprintf(line, sizeof(line), "%.*s", ok ? (int)length : 0, text);
        line[strcspn(line, "\r")] = 0;
        text += length + 1;
        if (!ok || !line[0] || line[0] == '#')
            continue;
        KTraceEvent e;
        if (!header)
            ok = header = !strcmp(line, HEADER);
        else
            ok = parseLine(line, &e) && append(out, &capacity, &e);
    }
    if (ok && header)
        return true;
    ktraceFree(out);
    return false;
}

void ktraceFree(KTrace *t)
{
    free(t->events);
    *t = (KTrace){0};
}

size_t ktraceLine(const KTraceEvent *e, char *out, size_t size)
{
    int n = 0;
    if (e->kind == KTRACE_MOUSE)
        n = snprintf(out, size, "mouse %" PRIu64 " %d %d %d %" PRIu32 " %d\n", e->us, e->values[0], e->values[1],
                     e->values[2], e->buttons, e->tracking);
    else if (e->kind == KTRACE_STICK)
        n = snprintf(out, size, "stick %" PRIu64 " %d %d %d %d %" PRIu32 "\n", e->us, e->values[0], e->values[1],
                     e->values[2], e->values[3], e->buttons);
    else
        n = snprintf(out, size, "touch %" PRIu64 " %d", e->us, e->count);
    for (int i = 0; e->kind == KTRACE_TOUCH && n >= 0 && (size_t)n < size && i <= e->count; i++) {
        const KTraceTouch *t = &e->touches[i];
        n += i == e->count ? snprintf(out + n, size - (size_t)n, "\n")
                           : snprintf(out + n, size - (size_t)n, " %" PRIu32 " %.2f %.2f %.2f", t->id, t->x, t->y,
                                      t->diameter);
    }
    return n > 0 && (size_t)n < size ? (size_t)n : 0;
}
