// SPDX-License-Identifier: AGPL-3.0-or-later
// mouse.h on the console: the Nmouse calls that libounce's PadPointer makes
// (pad_pointer.c) and no others, for player 1 and Handheld.
#include <switch.h>

#include "applog.h"
#include "gfx.h"
#include "mousecore.h"

static bool g_started;
static MouseCore g_core;

bool mouseInit(void)
{
    mouseCoreReset(&g_core);
    if (g_started)  // It couldn't be ended before.
        return true;
    Result rc = hidInitializeNmouse(NULL, 0, GFX_WIDTH, GFX_HEIGHT, HidNmousePointerType_Default);
    g_started = R_SUCCEEDED(rc);
    if (!g_started)
        appLog("mouse: hidInitializeNmouse: 0x%x", rc);
    return g_started;
}

void mouseExit(void)
{
    if (!g_started)
        return;
    Result rc = hidFinalizeNmouse();
    g_started = R_FAILED(rc);
    if (g_started)
        appLog("mouse: hidFinalizeNmouse: 0x%x", rc);
    mouseCoreReset(&g_core);
}

static void readDevice(HidNmouseHandle handle, uint64_t now_ns)
{
    u32 types = 0;
    if (R_FAILED(hidGetNmouseTypeSet(handle, &types)))
        return;
    uint32_t side = types & HidNmouseType_JoyLeft ? MOUSE_LEFT : types & HidNmouseType_JoyRight ? MOUSE_RIGHT : 0;
    HidNmouseStateWithDelta states[MOUSE_HISTORY];
    MouseRaw raw[MOUSE_HISTORY];
    size_t total = 0;
    if (!side || R_FAILED(hidGetNmouseStatesWithDelta(handle, states, MOUSE_HISTORY, &total)))
        return;
    total = total > MOUSE_HISTORY ? MOUSE_HISTORY : total;
    for (size_t i = 0; i < total; i++)
        raw[i] = (MouseRaw){states[i].sampling_number, states[i].delta_x, states[i].delta_y, states[i].wheel_delta_y,
                            states[i].buttons & HidMouseButton_Left ? MOUSE_DRAW : 0, states[i].flags};
    mouseCoreFeed(&g_core, handle.handle, side, raw, total, now_ns);
}

int mouseRead(MouseSample *out, uint64_t now_ns)
{
    static const HidNpadIdType IDS[2] = {HidNpadIdType_No1, HidNpadIdType_Handheld};
    if (!g_started)
        return 0;
    mouseCoreBegin(&g_core);
    for (int i = 0; i < 2; i++) {
        HidNmouseHandle handles[HID_NMOUSE_HANDLES_PER_NPAD];
        s32 found = 0;
        if (R_FAILED(hidGetNmouseHandles(handles, HID_NMOUSE_HANDLES_PER_NPAD, IDS[i], &found)))
            continue;
        for (s32 k = 0; k < found && k < HID_NMOUSE_HANDLES_PER_NPAD; k++)
            readDevice(handles[k], now_ns);
    }
    return mouseCoreEnd(&g_core, now_ns, out);
}

uint32_t mouseSides(void)
{
    return g_started ? mouseCoreSides(&g_core) : 0;
}
