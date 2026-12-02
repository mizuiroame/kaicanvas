// SPDX-License-Identifier: AGPL-3.0-or-later
// Host stand-in for source/updatefetch.c (the network is the console's): no
// thread and no request. The tests and the preview set what it says with
// updateHostSet, and see what the app asked for with updateHostAsked.
#include <stdio.h>
#include <string.h>

#include "update_host.h"

static UpdateStatus g_status;
static int g_checks, g_installs;

void updateFetchInit(const char *nro_path)
{
    memset(&g_status, 0, sizeof(g_status));
    g_status.place = updatePlaceOf(nro_path);
    g_checks = g_installs = 0;
}

static bool busy(void)
{
    return g_status.state == UPDATE_CHECKING || g_status.state == UPDATE_DOWNLOADING;
}

bool updateFetchCheck(void)
{
    if (busy())
        return false;
    g_checks++;
    g_status.state = UPDATE_CHECKING;
    g_status.serial++;
    return true;
}

bool updateFetchInstall(void)
{
    if (busy() || g_status.state != UPDATE_FOUND || g_status.place != UPDATE_PLACE_LOOSE)
        return false;
    g_installs++;
    g_status.state = UPDATE_DOWNLOADING;
    g_status.serial++;
    return true;
}

void updateFetchStatus(UpdateStatus *out)
{
    *out = g_status;
}

void updateFetchExit(void)
{
}

void updateHostSet(UpdateState state, UpdatePlace place, const char *tag, const char *error, float progress)
{
    g_status.state = state;
    g_status.place = place;
    snprintf(g_status.tag, sizeof(g_status.tag), "%s", tag ? tag : "");
    snprintf(g_status.error, sizeof(g_status.error), "%s", error ? error : "");
    g_status.progress = progress;
    g_status.serial++;
}

void updateHostAsked(int *checks, int *installs)
{
    *checks = g_checks;
    *installs = g_installs;
}
