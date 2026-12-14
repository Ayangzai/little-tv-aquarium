#include "glyph.h"

#include <string.h>

#include "config.h"

/* 12x12 点阵字符，仅保留气泡与涟漪；鱼由 ASCII Aquarium 原版字符串渲染。 */
static const char *const BUBBLE[] = {
    "............",
    "............",
    "....####....",
    "...#....#...",
    "..#......#..",
    "..#......#..",
    "...#....#...",
    "....####....",
    "............",
    "............",
    "............",
    "............"
};

static const char *const RIPPLE[] = {
    "............",
    "............",
    "............",
    ".##......##.",
    "..##....##..",
    "...######...",
    "............",
    "...######...",
    "..##....##..",
    ".##......##.",
    "............",
    "............"
};

static const char *const *const ART[GLYPH_COUNT] = {
    BUBBLE, RIPPLE
};

static uint16_t s_bits[GLYPH_COUNT][GLYPH_MAX_H];
static uint8_t s_w[GLYPH_COUNT];
static uint8_t s_h[GLYPH_COUNT];

void glyphInit()
{
    for (int g = 0; g < GLYPH_COUNT; ++g) {
        int width = 0;
        int rows = 0;
        for (int y = 0; y < GLYPH_MAX_H; ++y) {
            const char *row = ART[g][y];
            int len = (int)strlen(row);
            if (len > width) width = len;
            uint16_t bits = 0;
            for (int x = 0; x < len && x < GLYPH_MAX_W; ++x) {
                if (row[x] == '#') bits |= (uint16_t)(1u << (GLYPH_MAX_W - 1 - x));
            }
            s_bits[g][y] = bits;
            ++rows;
        }
        s_w[g] = (uint8_t)(width > GLYPH_MAX_W ? GLYPH_MAX_W : width);
        s_h[g] = (uint8_t)rows;
    }
}

int glyphWidth(GlyphId id)
{
    return s_w[(int)id];
}

int glyphHeight(GlyphId id)
{
    return s_h[(int)id];
}

void glyphDraw(uint16_t *fb, GlyphId id, int x, int y, uint16_t color, bool flipX)
{
    glyphDrawScaled(fb, id, x, y, 1, color, flipX);
}

void glyphDrawScaled(uint16_t *fb, GlyphId id, int x, int y, int scale, uint16_t color, bool flipX)
{
    if (scale < 1) scale = 1;

    for (int row = 0; row < s_h[(int)id]; ++row) {
        uint16_t bits = s_bits[(int)id][row];
        for (int col = 0; col < s_w[(int)id]; ++col) {
            if ((bits & (uint16_t)(1u << (GLYPH_MAX_W - 1 - col))) == 0) continue;
            int srcCol = flipX ? (s_w[(int)id] - 1 - col) : col;
            for (int sy = 0; sy < scale; ++sy) {
                int py = y + row * scale + sy;
                if (py < 0 || py >= LCD_HEIGHT) continue;
                for (int sx = 0; sx < scale; ++sx) {
                    int px = x + srcCol * scale + sx;
                    if (px < 0 || px >= LCD_WIDTH) continue;
                    fb[(size_t)py * LCD_WIDTH + px] = color;
                }
            }
        }
    }
}
