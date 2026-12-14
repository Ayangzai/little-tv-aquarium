#include "anim_math.h"

#include <math.h>

static int16_t s_sinTable[256];
static uint32_t s_rng = 0x1A2B3C4Du;

void animInit()
{
    for (int i = 0; i < 256; ++i) {
        double rad = 6.28318530717958647692 * (double)i / 256.0;
        s_sinTable[i] = (int16_t)(sin(rad) * 16384.0);
    }
    s_rng = 0x1A2B3C4Du;
}

int16_t sinQ14(uint8_t phase)
{
    return s_sinTable[phase];
}

int lerp8(int a, int b, uint8_t t8)
{
    return a + (((b - a) * (int)t8) >> 8);
}

int lerp16(int a, int b, uint16_t t16)
{
    return a + (int)(((int64_t)(b - a) * (int64_t)t16) >> 16);
}

uint32_t randNext()
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng;
}

int randRange(int lo, int hi)
{
    if (hi <= lo) return lo;
    return lo + (int)(randNext() % (uint32_t)(hi - lo + 1));
}
