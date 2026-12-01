// SPDX-License-Identifier: AGPL-3.0-or-later
// mouse.h for the host: a simulated source that the tests feed and can make fail.
#include "mouse.h"

#include <string.h>

bool g_sim_fails;
int g_sim_inits, g_sim_exits;
uint32_t g_sim_sides;
static MouseSample g_queue[MOUSE_SAMPLES];
static int g_count;
static bool g_on;

void simMouse(const MouseSample *samples, int count)
{
    memcpy(g_queue, samples, (size_t)count * sizeof(*samples));
    g_count = count;
}

bool mouseInit(void)
{
    g_sim_inits++;
    g_on = !g_sim_fails;
    return g_on;
}

void mouseExit(void)
{
    g_sim_exits++;
    g_on = false;
}

int mouseRead(MouseSample *out, uint64_t now_ns)
{
    (void)now_ns;
    int n = g_on ? g_count : 0;
    memcpy(out, g_queue, (size_t)n * sizeof(*out));
    g_count = 0;
    return n;
}

uint32_t mouseSides(void)
{
    return g_on ? g_sim_sides : 0;
}
