#include "backlight.h"

#include <Arduino.h>

#include "config.h"
#include "engine/anim_math.h"

static const int BACKLIGHT_CHANNEL = 0;
static const int BACKLIGHT_FREQ_HZ = 1000;
static const int BACKLIGHT_BITS = 8;
static const int BASE_DUTY = 185;
static const int SWING_DUTY = 35;

void backlightInit()
{
    ledcSetup(BACKLIGHT_CHANNEL, BACKLIGHT_FREQ_HZ, BACKLIGHT_BITS);
    ledcAttachPin(PIN_LCD_BL, BACKLIGHT_CHANNEL);
    ledcWrite(BACKLIGHT_CHANNEL, BASE_DUTY);
}

void backlightUpdate(uint32_t nowMs)
{
    /* 0.25Hz -> 每 25ms 相位推进 256*0.25*0.025 ≈ 1.6，取 2 就地查表。 */
    static uint8_t phase = 0;
    phase = (uint8_t)(phase + 2);

    int delta = (int)(((int32_t)sinQ14(phase) * SWING_DUTY) >> 14);
    int duty = BASE_DUTY + delta;
    if (duty < 0) duty = 0;
    if (duty > 255) duty = 255;
    ledcWrite(BACKLIGHT_CHANNEL, duty);

    (void)nowMs; /* 相位按帧推进，保留参数供后续精确计时改造 */
}
