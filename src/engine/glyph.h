#pragma once

#include <stdint.h>

enum GlyphId {
    GLYPH_BUBBLE = 0,
    GLYPH_RIPPLE,
    GLYPH_COUNT
};

/* 把 ASCII 点阵图一次性解析成位掩码，之后绘制只做位测试。 */
void glyphInit();

int glyphWidth(GlyphId id);
int glyphHeight(GlyphId id);

/* 透明背景：只有字符笔画像素被写入；flipX 用于鱼转向。 */
void glyphDraw(uint16_t *fb, GlyphId id, int x, int y, uint16_t color, bool flipX);

/* 整数倍放大绘制，用于棱镜上的主视觉主体。 */
void glyphDrawScaled(uint16_t *fb, GlyphId id, int x, int y, int scale, uint16_t color, bool flipX);
