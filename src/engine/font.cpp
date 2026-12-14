#include "font.h"

#include <math.h>

#include "config.h"

/* 5x7 点阵，字符 A-Z / 0-9 / 空格 / : - / . */
static const char *const FONT[] = {
    /* A */ ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#",
    /* B */ "####.", "#...#", "#...#", "####.", "#...#", "#...#", "####.",
    /* C */ ".####", "#....", "#....", "#....", "#....", "#....", ".####",
    /* D */ "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####.",
    /* E */ "#####", "#....", "#....", "####.", "#....", "#....", "#####",
    /* F */ "#####", "#....", "#....", "####.", "#....", "#....", "#....",
    /* G */ ".####", "#....", "#....", "#.###", "#...#", "#...#", ".###.",
    /* H */ "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#",
    /* I */ "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####",
    /* J */ "..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##..",
    /* K */ "#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#",
    /* L */ "#....", "#....", "#....", "#....", "#....", "#....", "#####",
    /* M */ "#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#",
    /* N */ "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#",
    /* O */ ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###.",
    /* P */ "####.", "#...#", "#...#", "####.", "#....", "#....", "#....",
    /* Q */ ".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#",
    /* R */ "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#",
    /* S */ ".####", "#....", "#....", ".###.", "....#", "....#", "####.",
    /* T */ "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..",
    /* U */ "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###.",
    /* V */ "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#..",
    /* W */ "#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#",
    /* X */ "#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#",
    /* Y */ "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#..",
    /* Z */ "#####", "....#", "...#.", "..#..", ".#...", "#....", "#####",
    /* 0 */ ".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###.",
    /* 1 */ "..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###.",
    /* 2 */ ".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####",
    /* 3 */ "####.", "....#", "....#", ".###.", "....#", "....#", "####.",
    /* 4 */ "...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#.",
    /* 5 */ "#####", "#....", "#....", "####.", "....#", "....#", "####.",
    /* 6 */ ".###.", "#....", "#....", "####.", "#...#", "#...#", ".###.",
    /* 7 */ "#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#...",
    /* 8 */ ".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###.",
    /* 9 */ ".###.", "#...#", "#...#", ".####", "....#", "....#", ".###.",
    /* space */ ".....", ".....", ".....", ".....", ".....", ".....", ".....",
    /* : */ ".....", "..#..", "..#..", ".....", "..#..", "..#..", ".....",
    /* - */ ".....", ".....", ".....", "#####", ".....", ".....", ".....",
    /* / */ "....#", "....#", "...#.", "..#..", ".#...", "#....", "#....",
    /* . */ ".....", ".....", ".....", ".....", ".....", "..#..", "..#..",
    /* > */ "#....", ".#...", "..#..", "...#.", "..#..", ".#...", "#....",
    /* < */ "....#", "...#.", "..#..", ".#...", "..#..", "...#.", "....#",
    /* ( */ "..##.", ".#...", ".#...", ".#...", ".#...", ".#...", "..##.",
    /* ) */ ".##..", "...#.", "...#.", "...#.", "...#.", "...#.", ".##..",
    /* ' */ "..#..", "..#..", ".....", ".....", ".....", ".....", ".....",
    /* o */ ".....", ".###.", "#...#", "#...#", "#...#", ".###.", ".....",
    /* * */ ".....", "#.#.#", ".###.", "#####", ".###.", "#.#.#", ".....",
    /* ` */ ".#...", "..#..", ".....", ".....", ".....", ".....", ".....",
    /* { */ "...##", "..#..", ".#...", "..#..", "..#..", "...#.", "...##",
    /* } */ "##...", "..#..", "...#.", "..#..", "..#..", ".#...", "##...",
    /* ~ */ ".....", ".#..#", "#.##.", ".....", ".....", ".....", "....."
};

static const int FONT_GLYPH_COUNT = (int)(sizeof(FONT) / sizeof(FONT[0]));

static int fontIndex(char c)
{
    if (c == 'o') return 46;
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= '0' && c <= '9') return 26 + (c - '0');
    if (c == ' ') return 36;
    if (c == ':') return 37;
    if (c == '-') return 38;
    if (c == '/') return 39;
    if (c == '.') return 40;
    if (c == '>') return 41;
    if (c == '<') return 42;
    if (c == '(') return 43;
    if (c == ')') return 44;
    if (c == '\'') return 45;
    if (c == '*') return 47;
    if (c == '`') return 48;
    if (c == '{') return 49;
    if (c == '}') return 50;
    if (c == '~') return 51;
    return 36;
}

static void drawCharFlipped(uint16_t *fb, char c, int x, int y, int scale, uint16_t color, bool flipX)
{
    if (scale < 1) scale = 1;
    int index = fontIndex(c);
    if (index < 0 || index >= FONT_GLYPH_COUNT) return;

    const char *const *rows = &FONT[index * 7];
    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < 5; ++col) {
            if (rows[row][col] != '#') continue;
            int drawCol = flipX ? (4 - col) : col;
            for (int sy = 0; sy < scale; ++sy) {
                int py = y + row * scale + sy;
                if (py < 0 || py >= LCD_HEIGHT) continue;
                for (int sx = 0; sx < scale; ++sx) {
                    int px = x + drawCol * scale + sx;
                    if (px < 0 || px >= LCD_WIDTH) continue;
                    fb[(size_t)py * LCD_WIDTH + px] = color;
                }
            }
        }
    }
}

void fontDrawChar(uint16_t *fb, char c, int x, int y, int scale, uint16_t color)
{
    drawCharFlipped(fb, c, x, y, scale, color, false);
}

void fontDrawCharFlipped(uint16_t *fb, char c, int x, int y, int scale, uint16_t color)
{
    drawCharFlipped(fb, c, x, y, scale, color, true);
}

void fontDrawText(uint16_t *fb, const char *text, int x, int y, int scale, uint16_t color)
{
    if (text == nullptr) return;
    int cursor = x;
    for (int i = 0; text[i] != '\0'; ++i) {
        fontDrawChar(fb, text[i], cursor, y, scale, color);
        cursor += 6 * scale;
    }
}

void fontDrawTextFlipped(uint16_t *fb, const char *text, int x, int y, int scale, uint16_t color)
{
    if (text == nullptr) return;
    int len = 0;
    while (text[len] != '\0') ++len;
    int cursor = x;
    for (int i = len - 1; i >= 0; --i) {
        drawCharFlipped(fb, text[i], cursor, y, scale, color, true);
        cursor += 6 * scale;
    }
}

int fontTextWidth(const char *text, int scale)
{
    if (text == nullptr) return 0;
    int count = 0;
    while (text[count] != '\0') ++count;
    return count * 6 * scale;
}

/* ---------- 亚像素抗锯齿绘制 ---------- */

/* 固定覆盖缓冲：字符最大 5*1.8 x 7*1.8 点（头部 1.8 倍、身体 1.25 倍），
 * 即约 11x14 像素，24x24 已留足余量；相比原 48x40(1920B) 省 1.3KB DRAM。零动态分配。 */
static uint8_t s_cov[24 * 24];

static void blendAdd565(uint16_t *fb, int x, int y, uint16_t color, int alpha)
{
    if (alpha <= 0 || x < 0 || x >= LCD_WIDTH || y < 0 || y >= LCD_HEIGHT) return;
    if (alpha > 255) alpha = 255;
    uint16_t dst = fb[(size_t)y * LCD_WIDTH + x];
    int sr = (color >> 11) & 0x1F, sg = (color >> 5) & 0x3F, sb = color & 0x1F;
    int dr = (dst >> 11) & 0x1F, dg = (dst >> 5) & 0x3F, db = dst & 0x1F;
    int r = dr + (sr - dr) * alpha / 255;
    int g = dg + (sg - dg) * alpha / 255;
    int b = db + (sb - db) * alpha / 255;
    fb[(size_t)y * LCD_WIDTH + x] = (uint16_t)((r << 11) | (g << 5) | b);
}

void fontDrawCharAA(uint16_t *fb, char c, float x, float y, float sx, float sy,
                    uint16_t color, bool flipX)
{
    int index = fontIndex(c);
    if (index < 0 || index >= FONT_GLYPH_COUNT) return;
    if (sx < 0.05f) sx = 0.05f;
    if (sy < 0.5f) sy = 0.5f;
    if (sy > 3.5f) sy = 3.5f;

    int x0 = (int)floorf(x), y0 = (int)floorf(y);
    int w = (int)(5.0f * sx + 2.0f);
    int h = (int)(7.0f * sy + 2.0f);
    if (w > 24) w = 24;
    if (h > 24) h = 24;

    /* 逐输出像素累计字形覆盖：点阵块按面积重叠累加，天然亚像素平滑。 */
    for (int i = 0; i < w * h; ++i) s_cov[i] = 0;
    const char *const *rows = &FONT[index * 7];
    for (int row = 0; row < 7; ++row) {
        float py0 = y + row * sy;
        int iy0 = (int)floorf(py0) - y0;
        int iy1 = (int)floorf(py0 + sy - 0.0001f) - y0;
        for (int col = 0; col < 5; ++col) {
            if (rows[row][col] != '#') continue;
            int sc = flipX ? (4 - col) : col;
            float px0 = x + sc * sx;
            int ix0 = (int)floorf(px0) - x0;
            int ix1 = (int)floorf(px0 + sx - 0.0001f) - x0;
            for (int iy = iy0; iy <= iy1; ++iy) {
                if (iy < 0 || iy >= h) continue;
                float oy = fminf(py0 + sy, (float)(y0 + iy + 1)) - fmaxf(py0, (float)(y0 + iy));
                if (oy <= 0.0f) continue;
                for (int ix = ix0; ix <= ix1; ++ix) {
                    if (ix < 0 || ix >= w) continue;
                    float ox = fminf(px0 + sx, (float)(x0 + ix + 1)) - fmaxf(px0, (float)(x0 + ix));
                    if (ox <= 0.0f) continue;
                    int a = (int)(ox * oy * 255.0f) + s_cov[iy * w + ix];
                    s_cov[iy * w + ix] = (uint8_t)(a > 255 ? 255 : a);
                }
            }
        }
    }
    for (int iy = 0; iy < h; ++iy) {
        for (int ix = 0; ix < w; ++ix) {
            blendAdd565(fb, x0 + ix, y0 + iy, color, s_cov[iy * w + ix]);
        }
    }
}
