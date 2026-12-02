// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fitcheck.h"

#include <stdio.h>
#include <string.h>

static char g_notes[FIT_NOTES_MAX][FIT_TEXT_MAX];
static int g_count;

void fitNote(const char *text)
{
    for (int i = 0; i < g_count; i++)
        if (!strncmp(g_notes[i], text, FIT_TEXT_MAX - 1))
            return;
    if (g_count < FIT_NOTES_MAX)
        snprintf(g_notes[g_count++], FIT_TEXT_MAX, "%s", text);
}

int fitTake(char out[FIT_NOTES_MAX][FIT_TEXT_MAX])
{
    int n = g_count;
    memcpy(out, g_notes, sizeof(g_notes));
    g_count = 0;
    return n;
}
