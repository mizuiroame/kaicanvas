// SPDX-License-Identifier: AGPL-3.0-or-later
// Host stand-ins for the console-only parts the screens use: the console's keyboard (a scripted answer).
#include <stdio.h>

#include "keyboard_system.h"

const char *g_preview_typed = NULL;  // What the next keyboard "types"; NULL cancels it.

SystemKeyboardResult systemKeyboardInput(const char *title, const char *initial, char *out, size_t size,
                                         size_t max_length)
{
    (void)title;
    (void)initial;
    (void)max_length;
    if (!g_preview_typed)
        return SYSTEM_KEYBOARD_CANCELLED;
    snprintf(out, size, "%s", g_preview_typed);
    g_preview_typed = NULL;
    return SYSTEM_KEYBOARD_OK;
}

SystemKeyboardResult systemKeyboardPassword(const char *title, char *out, size_t size, size_t max_length)
{
    (void)title;
    (void)out;
    (void)size;
    (void)max_length;
    return SYSTEM_KEYBOARD_CANCELLED;
}
