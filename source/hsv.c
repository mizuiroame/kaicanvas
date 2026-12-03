// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hsv.h"

#include <math.h>

static int clampStep(int v, int most)
{
    return v < 0 ? 0 : v > most ? most : v;
}

uint32_t hsvToRgb(Hsv c)
{
    float h = (float)(((c.hue % HSV_HUE_STEPS) + HSV_HUE_STEPS) % HSV_HUE_STEPS) * 360.0f / HSV_HUE_STEPS;
    float s = (float)clampStep(c.saturation, HSV_LEVEL_STEPS) / HSV_LEVEL_STEPS;
    float v = (float)clampStep(c.value, HSV_LEVEL_STEPS) / HSV_LEVEL_STEPS;
    float chroma = v * s, x = chroma * (1 - fabsf(fmodf(h / 60.0f, 2) - 1)), m = v - chroma;
    float rgb[3];
    int sector = (int)(h / 60.0f) % 6;
    static const int ORDER[6][3] = {{0, 1, 2}, {1, 0, 2}, {2, 0, 1}, {2, 1, 0}, {1, 2, 0}, {0, 2, 1}};
    const float parts[3] = {chroma, x, 0};
    for (int i = 0; i < 3; i++)
        rgb[i] = parts[ORDER[sector][i]] + m;
    uint32_t out = 0;
    for (int i = 0; i < 3; i++)
        out = out << 8 | (uint32_t)lroundf(rgb[i] * 255.0f);
    return out;
}

Hsv hsvFromRgb(uint32_t rgb)
{
    float r = (float)(rgb >> 16 & 255) / 255.0f, g = (float)(rgb >> 8 & 255) / 255.0f, b = (float)(rgb & 255) / 255.0f;
    float most = fmaxf(r, fmaxf(g, b)), least = fminf(r, fminf(g, b)), chroma = most - least, h = 0;
    if (chroma > 0 && most == r)
        h = 60.0f * fmodf((g - b) / chroma + 6.0f, 6.0f);
    else if (chroma > 0 && most == g)
        h = 60.0f * ((b - r) / chroma + 2.0f);
    else if (chroma > 0)
        h = 60.0f * ((r - g) / chroma + 4.0f);
    Hsv c = {(int)lroundf(h / (360.0f / HSV_HUE_STEPS)) % HSV_HUE_STEPS,
             (int)lroundf((most > 0 ? chroma / most : 0) * HSV_LEVEL_STEPS), (int)lroundf(most * HSV_LEVEL_STEPS)};
    return c;
}
