#pragma once

#include <stdint.h>

/* 5x7 点阵大写字母/数字，用于棱镜上的清晰读数。 */
void fontDrawChar(uint16_t *fb, char c, int x, int y, int scale, uint16_t color);
/* 单字符水平镜像，用于鱼转向时逐字符摆尾渲染。 */
void fontDrawCharFlipped(uint16_t *fb, char c, int x, int y, int scale, uint16_t color);
/* 亚像素抗锯齿绘制：位置/横向缩放为浮点，消除整数像素跳动；
 * sx 可小于 1 用于转身时的水平压缩。内部用固定覆盖缓冲，零动态分配。 */
void fontDrawCharAA(uint16_t *fb, char c, float x, float y, float sx, float sy,
                    uint16_t color, bool flipX);
void fontDrawText(uint16_t *fb, const char *text, int x, int y, int scale, uint16_t color);
void fontDrawTextFlipped(uint16_t *fb, const char *text, int x, int y, int scale, uint16_t color);
int fontTextWidth(const char *text, int scale);
