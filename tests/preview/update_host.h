// SPDX-License-Identifier: AGPL-3.0-or-later
// The host's updatefetch (update_host.c): what the update check says, set by the tests.
#pragma once

#include "updatefetch.h"

void updateHostSet(UpdateState state, UpdatePlace place, const char *tag, const char *error, float progress);
// How many checks and installs the app started since updateFetchInit.
void updateHostAsked(int *checks, int *installs);
