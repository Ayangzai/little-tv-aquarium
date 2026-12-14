#pragma once

#include <stdint.h>

/* GPIO5 -> LCD LEDA，LEDC 8bit PWM。 */
void backlightInit();

/* 约 0.25Hz 低频"呼吸"亮度微调，不参与像素计算。 */
void backlightUpdate(uint32_t nowMs);
