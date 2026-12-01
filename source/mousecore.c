// SPDX-License-Identifier: AGPL-3.0-or-later
#include "mousecore.h"

#include <string.h>

#include "buttons.h"

void mouseCoreReset(MouseCore *m)
{
    memset(m, 0, sizeof(*m));
}

void mouseCoreBegin(MouseCore *m)
{
    for (int i = 0; i < m->count; i++) {
        m->devices[i].seen = m->devices[i].active = false;
        m->devices[i].fresh_count = 0;
    }
}

static MouseDevice *deviceOf(MouseCore *m, uint64_t handle, uint32_t side)
{
    for (int i = 0; i < m->count; i++)
        if (m->devices[i].handle == handle)
            return &m->devices[i];
    if (m->count == MOUSE_DEVICES)
        return NULL;
    m->devices[m->count] = (MouseDevice){.handle = handle, .side = side};
    return &m->devices[m->count++];
}

static void addSample(MouseDevice *d, const MouseRaw *raw, uint64_t now_ns)
{
    bool tracked = (raw->flags & MOUSE_TRACKED) != 0;
    if (tracked) {
        d->on_table = true;
        d->tracked_ns = now_ns;
    }
    uint32_t before = d->buttons, pressed = raw->buttons & ~d->raw_buttons;
    d->raw_buttons = raw->buttons;
    d->buttons &= raw->buttons;
    if (d->on_table)
        d->buttons |= pressed & MOUSE_DRAW;
    MouseSample s = {.buttons = d->buttons};
    if (tracked) {
        s.dx = (float)raw->dx;
        s.dy = (float)raw->dy;
    }
    if (d->on_table)
        s.wheel = (float)raw->wheel;
    d->active = d->active || s.dx != 0 || s.dy != 0 || s.wheel != 0 || d->buttons != before;
    d->fresh[d->fresh_count++] = s;
}

void mouseCoreFeed(MouseCore *m, uint64_t handle, uint32_t side, const MouseRaw *raw, size_t count, uint64_t now_ns)
{
    MouseDevice *d = deviceOf(m, handle, side);
    if (!d)
        return;
    d->seen = true;
    d->side = side;
    count = count > MOUSE_HISTORY ? MOUSE_HISTORY : count;
    uint64_t numbers[MOUSE_HISTORY] = {0};
    for (size_t i = 0; i < count; i++)
        numbers[i] = raw[i].number;
    bool known = d->ring.started;
    size_t fresh = sampleRingNew(&d->ring, numbers, count);
    if (!known) {  // Just found: what it holds isn't a press, and where it came from isn't a move.
        d->raw_buttons = count ? raw[0].buttons : 0;
        return;
    }
    for (size_t i = fresh; i-- > 0;)
        addSample(d, &raw[i], now_ns);
}

// The Joy-Cons that went away are forgotten.
static void forgetUnseen(MouseCore *m)
{
    int kept = 0;
    for (int i = 0; i < m->count; i++)
        if (m->devices[i].seen)
            m->devices[kept++] = m->devices[i];
    m->count = kept;
}

static MouseDevice *followed(MouseCore *m)
{
    MouseDevice *now = NULL, *other = NULL;
    for (int i = 0; i < m->count; i++) {
        MouseDevice *d = &m->devices[i];
        if (d->handle == m->followed)
            now = d;
        else if (d->active)
            other = d;
    }
    if (now && (now->active || now->buttons))  // A stroke isn't taken by the other hand.
        return now;
    if (other)
        m->followed = other->handle;
    return other ? other : now;
}

int mouseCoreEnd(MouseCore *m, uint64_t now_ns, MouseSample *out)
{
    forgetUnseen(m);
    const MouseDevice *d = followed(m);
    int n = 0;
    if (!d || (d->fresh_count == 0 && d->buttons != m->sent)) {
        m->followed = d ? m->followed : 0;
        if (m->sent != 0)  // It went away pressed: that's letting go.
            out[n++] = (MouseSample){0};
        m->sent = 0;
    }
    for (int i = 0; d && i < d->fresh_count; i++)
        out[n++] = d->fresh[i];
    if (n > 0)
        m->sent = out[n - 1].buttons;
    for (int i = 0; i < m->count; i++) {
        MouseDevice *k = &m->devices[i];
        if (!k->buttons && now_ns - k->tracked_ns > MOUSE_OFF_TABLE_NS)
            k->on_table = false;
    }
    return n;
}

uint32_t mouseCoreSides(const MouseCore *m)
{
    uint32_t sides = 0;
    for (int i = 0; i < m->count; i++)
        if (m->devices[i].on_table)
            sides |= m->devices[i].side;
    return sides;
}

PadInput mousePad(PadInput pad, uint32_t sides)
{
    uint64_t taken = 0;
    if (sides & MOUSE_LEFT) {
        taken |= HidNpadButton_L | HidNpadButton_ZL | HidNpadButton_StickLLeft | HidNpadButton_StickLUp |
                 HidNpadButton_StickLRight | HidNpadButton_StickLDown;
        pad.lx = pad.ly = 0;
    }
    if (sides & MOUSE_RIGHT) {
        taken |= HidNpadButton_R | HidNpadButton_ZR | HidNpadButton_StickRLeft | HidNpadButton_StickRUp |
                 HidNpadButton_StickRRight | HidNpadButton_StickRDown;
        pad.rx = pad.ry = 0;
    }
    pad.pressed &= ~taken;
    pad.held &= ~taken;
    return pad;
}
