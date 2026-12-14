#pragma once

#include <stdint.h>

/* LCD CS 在原理图上硬接 GND，全程选中，无需软件拉片选。 */
void lcdInit();

/* 把帧缓冲中的矩形区域刷到屏幕；fb 为完整 240x240 缓冲区首地址。 */
void lcdFlushRect(int x, int y, int w, int h, const uint16_t *fb);
