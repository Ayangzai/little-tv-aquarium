#pragma once

#include <stdint.h>

/* 原理图：AD0 接 3V3 -> 地址 0x69；INT 未引出，只能轮询。 */
bool mpuInit();

/* 返回 false 表示 I2C 读取失败，调用方应保留上一帧姿态。 */
bool mpuReadAccel(int16_t *ax, int16_t *ay, int16_t *az);
