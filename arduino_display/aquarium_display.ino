/*
 * 赛博鱼缸 · 展示版（无 MPU6050 传感器）— 脏矩形局部刷新优化版
 * ------------------------------------------------------------
 * 硬件（按原理图核对）：ESP32-PICO-D4，240MHz，320KB SRAM，4MB Flash
 *   + LCD-240x240（ST7789，SPI，硬件 SPI_MODE3）
 * 接线：SCK=IO18  MOSI=IO23  DC=IO2  RES=IO4  CS 接地(GND)  背光=IO5
 *
 * 本次优化（针对“背光亮但不显示 / 只有 21 FPS”）：
 *   1) 显示修复：初始化严格对齐已验证可显示的例程——
 *      SPI.begin(18, -1, 23, -1) → SPI 20MHz → tft.init(240, 240, SPI_MODE3)
 *      → setRotation(1)。旧版漏了 SPI.begin 引脚绑定、用默认 MODE0、40MHz 过高。
 *   2) 帧率优化：旧版每帧整屏(两条带共 115200 字节)重绘+刷屏，@20MHz 光传输就要
 *      46ms，物理上不可能达到 30FPS。改为脏矩形局部刷新：只渲染并推送变化的
 *      小矩形；水面焦散/珊瑚/水草每 2 帧更新一次(相位+2，动画速率不变)。
 *   3) 内存更省：静态临时缓冲 s_buf 由 240*120*2=57600B 缩到 7680*2=15360B，
 *      静态 RAM 由约 80KB 降到约 38KB；全程零堆分配、零 String。
 *   4) 所有绘制函数按当前脏矩形裁剪；超面积矩形自动按行拆块，最坏情况也安全。
 *
 * 依赖库（Arduino IDE → 管理库 里安装）：
 *   - Adafruit GFX Library
 *   - Adafruit ST7789 Library（会自动带上 Adafruit BusIO）
 *
 * 用法：用 Arduino IDE 打开本文件（aquarium_display.ino），
 *       开发板选 "ESP32 Dev Module"，直接点上传即可。
 */

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>

/* ======================== 引脚与基本参数 ======================== */

#define PIN_LCD_SCK   18
#define PIN_LCD_MOSI  23
#define PIN_LCD_DC    2
#define PIN_LCD_RES   4
#define PIN_LCD_CS    -1     /* 硬件 CS 接地，不需要软件控制 */
#define PIN_LCD_BL    5      /* 背光 LEDA */

#define LCD_WIDTH             240
#define LCD_HEIGHT            240
#define LCD_SPI_HZ            20000000L  /* 20MHz：已验证可显示；走线短可升 26666667/40000000 */
#define LCD_ROTATION          1          /* 1 = 与可显示测试例程一致 */
#define FRAME_PERIOD_MS       33         /* 30 FPS 节拍（脏矩形局部刷新） */
#define RECT_BUF_PIXELS       7680       /* 临时缓冲 7680 px = 15360B（240x32 或 96x80） */
#define MAX_DIRTY_RECTS       64

/* 鱼缸对象池 */
#define AQUARIUM_FISH_MAX     6
#define AQUARIUM_BUBBLE_MAX   12
#define AQUARIUM_WEED_MAX     4

/* 硬件内存预算（原理图：ESP32-PICO-D4，320KB SRAM / 4MB Flash） */
#define HW_RAM_BYTES          (320UL * 1024UL)
#define HW_FLASH_BYTES        (4UL * 1024UL * 1024UL)
#define RECT_BYTES            ((uint32_t)RECT_BUF_PIXELS * sizeof(uint16_t))  /* 15360 B */

static Adafruit_ST7789 tft = Adafruit_ST7789(PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RES);

/* 脏矩形临时缓冲（DRAM .bss，15360B，4 字节对齐）：一次只渲染并推送一块变化区域。
 * s_ox/s_oy/s_w/s_h 为当前正在渲染的脏矩形（屏幕坐标），绘制函数据此做双向裁剪。 */
static uint16_t s_buf[RECT_BUF_PIXELS] __attribute__((aligned(4)));
static int s_ox = 0, s_oy = 0, s_w = 1, s_h = 1;

static inline bool inRect(int x, int y)
{
    return (unsigned)(x - s_ox) < (unsigned)s_w && (unsigned)(y - s_oy) < (unsigned)s_h;
}

static inline uint16_t *rectPtr(int x, int y)
{
    return &s_buf[(size_t)(y - s_oy) * (size_t)s_w + (size_t)(x - s_ox)];
}

/* 脏矩形列表 + 收集辅助（超容量矩形由 processRect 自动按行拆分）。 */
struct DirtyRect { int16_t x, y, w, h; };
static DirtyRect s_dirty[MAX_DIRTY_RECTS];
static int s_dirtyCount = 0;

static inline bool boxOverlaps(int ax, int ay, int aw, int ah,
                               int bx, int by, int bw, int bh)
{
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static void addRect(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    if (s_dirtyCount >= MAX_DIRTY_RECTS) return;
    DirtyRect &r = s_dirty[s_dirtyCount++];
    r.x = (int16_t)x; r.y = (int16_t)y; r.w = (int16_t)w; r.h = (int16_t)h;
}

/* 运动对象：合并 old/new 包围盒；若合并后过大（例如水母回底瞬移）则分开两块。 */
static void addMovedRect(int ox, int oy, int ow, int oh,
                         int nx, int ny, int nw, int nh)
{
    if (ow <= 0 || oh <= 0) { addRect(nx, ny, nw, nh); return; }
    int ux0 = ox < nx ? ox : nx;
    int uy0 = oy < ny ? oy : ny;
    int ux1 = (ox + ow) > (nx + nw) ? (ox + ow) : (nx + nw);
    int uy1 = (oy + oh) > (ny + nh) ? (oy + oh) : (ny + nh);
    int uw = ux1 - ux0, uh = uy1 - uy0;
    if (uw * uh <= 6000) {
        addRect(ux0, uy0, uw, uh);
    } else {
        addRect(ox, oy, ow, oh);
        addRect(nx, ny, nw, nh);
    }
}

static void processRect(int x, int y, int w, int h);   /* 定义见文件末尾 */

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/* ======================== 动画数学 ======================== */

/* 256 点 Q14 正弦表直接放 Flash 常量区：省 512B RAM，也省掉启动时 256 次 sin() 运算。 */
static const int16_t SIN_Q14[256] = {
         0,    402,    803,   1205,   1605,   2005,   2404,   2801,
      3196,   3589,   3980,   4369,   4756,   5139,   5519,   5896,
      6269,   6639,   7005,   7366,   7723,   8075,   8423,   8765,
      9102,   9434,   9759,  10079,  10393,  10701,  11002,  11297,
     11585,  11866,  12139,  12406,  12665,  12916,  13159,  13395,
     13622,  13842,  14053,  14255,  14449,  14634,  14810,  14978,
     15136,  15286,  15426,  15557,  15678,  15790,  15892,  15985,
     16069,  16142,  16206,  16260,  16305,  16339,  16364,  16379,
     16384,  16379,  16364,  16339,  16305,  16260,  16206,  16142,
     16069,  15985,  15892,  15790,  15678,  15557,  15426,  15286,
     15136,  14978,  14810,  14634,  14449,  14255,  14053,  13842,
     13622,  13395,  13159,  12916,  12665,  12406,  12139,  11866,
     11585,  11297,  11002,  10701,  10393,  10079,   9759,   9434,
      9102,   8765,   8423,   8075,   7723,   7366,   7005,   6639,
      6269,   5896,   5519,   5139,   4756,   4369,   3980,   3589,
      3196,   2801,   2404,   2005,   1605,   1205,    803,    402,
         0,   -402,   -803,  -1205,  -1605,  -2005,  -2404,  -2801,
     -3196,  -3589,  -3980,  -4369,  -4756,  -5139,  -5519,  -5896,
     -6269,  -6639,  -7005,  -7366,  -7723,  -8075,  -8423,  -8765,
     -9102,  -9434,  -9759, -10079, -10393, -10701, -11002, -11297,
    -11585, -11866, -12139, -12406, -12665, -12916, -13159, -13395,
    -13622, -13842, -14053, -14255, -14449, -14634, -14810, -14978,
    -15136, -15286, -15426, -15557, -15678, -15790, -15892, -15985,
    -16069, -16142, -16206, -16260, -16305, -16339, -16364, -16379,
    -16384, -16379, -16364, -16339, -16305, -16260, -16206, -16142,
    -16069, -15985, -15892, -15790, -15678, -15557, -15426, -15286,
    -15136, -14978, -14810, -14634, -14449, -14255, -14053, -13842,
    -13622, -13395, -13159, -12916, -12665, -12406, -12139, -11866,
    -11585, -11297, -11002, -10701, -10393, -10079,  -9759,  -9434,
     -9102,  -8765,  -8423,  -8075,  -7723,  -7366,  -7005,  -6639,
     -6269,  -5896,  -5519,  -5139,  -4756,  -4369,  -3980,  -3589,
     -3196,  -2801,  -2404,  -2005,  -1605,  -1205,   -803,   -402
};
static uint32_t s_rng = 0x1A2B3C4Du;

/* phase: 0..255 对应一个完整正弦周期；返回 Q14 定点值 [-16384, 16383]。 */
static inline int16_t sinQ14(uint8_t phase)
{
    return SIN_Q14[phase];
}

static int lerp8(int a, int b, uint8_t t8)
{
    return a + (((b - a) * (int)t8) >> 8);
}

/* 轻量 LCG，避免 <random> 与动态分配。 */
static uint32_t randNext()
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng;
}

static int randRange(int lo, int hi)
{
    if (hi <= lo) return lo;
    return lo + (int)(randNext() % (uint32_t)(hi - lo + 1));
}

/* ======================== 5x7 点阵字模 ======================== */

/* 5x7 点阵压缩为每行 1 字节（低 5 位，bit4=最左列）：52 字符 x 7 行 = 364 字节。
 * 放 Flash 常量区：相比字符串指针表省约 3KB Flash，并少一层指针解引用。 */
static const uint8_t FONT_BITS[][7] = {
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},  /* A */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},  /* B */
    {0x0F,0x10,0x10,0x10,0x10,0x10,0x0F},  /* C */
    {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},  /* D */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},  /* E */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},  /* F */
    {0x0F,0x10,0x10,0x17,0x11,0x11,0x0E},  /* G */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},  /* H */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x1F},  /* I */
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},  /* J */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11},  /* K */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},  /* L */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},  /* M */
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11},  /* N */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},  /* O */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},  /* P */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},  /* Q */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},  /* R */
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},  /* S */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},  /* T */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},  /* U */
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},  /* V */
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11},  /* W */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},  /* X */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},  /* Y */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},  /* Z */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},  /* 0 */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},  /* 1 */
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},  /* 2 */
    {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E},  /* 3 */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},  /* 4 */
    {0x1F,0x10,0x10,0x1E,0x01,0x01,0x1E},  /* 5 */
    {0x0E,0x10,0x10,0x1E,0x11,0x11,0x0E},  /* 6 */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},  /* 7 */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},  /* 8 */
    {0x0E,0x11,0x11,0x0F,0x01,0x01,0x0E},  /* 9 */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00},  /* space */
    {0x00,0x04,0x04,0x00,0x04,0x04,0x00},  /* : */
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00},  /* - */
    {0x01,0x01,0x02,0x04,0x08,0x10,0x10},  /* / */
    {0x00,0x00,0x00,0x00,0x00,0x04,0x04},  /* . */
    {0x10,0x08,0x04,0x02,0x04,0x08,0x10},  /* > */
    {0x01,0x02,0x04,0x08,0x04,0x02,0x01},  /* < */
    {0x06,0x08,0x08,0x08,0x08,0x08,0x06},  /* ( */
    {0x0C,0x02,0x02,0x02,0x02,0x02,0x0C},  /* ) */
    {0x04,0x04,0x00,0x00,0x00,0x00,0x00},  /* ' */
    {0x00,0x0E,0x11,0x11,0x11,0x0E,0x00},  /* o */
    {0x00,0x15,0x0E,0x1F,0x0E,0x15,0x00},  /* * */
    {0x08,0x04,0x00,0x00,0x00,0x00,0x00},  /* ` */
    {0x03,0x04,0x08,0x04,0x04,0x02,0x03},  /* { */
    {0x18,0x04,0x02,0x04,0x04,0x08,0x18},  /* } */
    {0x00,0x09,0x16,0x00,0x00,0x00,0x00},  /* ~ */
};
static const int FONT_GLYPH_COUNT = (int)(sizeof(FONT_BITS) / sizeof(FONT_BITS[0]));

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

/* 整数倍缩放字符（左上角坐标，标题用）。 */
static void fontDrawChar(char c, int x, int y, int scale, uint16_t color)
{
    if (scale < 1) scale = 1;
    int index = fontIndex(c);
    if (index < 0 || index >= FONT_GLYPH_COUNT) return;

    const uint8_t *rows = FONT_BITS[index];
    for (int row = 0; row < 7; ++row) {
        uint8_t bits = rows[row];
        for (int col = 0; col < 5; ++col) {
            if ((bits & (1u << (4 - col))) == 0) continue;
            for (int sy = 0; sy < scale; ++sy) {
                int py = y + row * scale + sy;
                for (int sx = 0; sx < scale; ++sx) {
                    int px = x + col * scale + sx;
                    if (!inRect(px, py)) continue;
                    *rectPtr(px, py) = color;
                }
            }
        }
    }
}

static void fontDrawText(const char *text, int x, int y, int scale, uint16_t color)
{
    if (text == nullptr) return;
    int cursor = x;
    for (int i = 0; text[i] != '\0'; ++i) {
        fontDrawChar(text[i], cursor, y, scale, color);
        cursor += 6 * scale;
    }
}

/* ---------- 亚像素抗锯齿绘制（鱼的游动主体用） ---------- */

static void blendAdd565(int x, int y, uint16_t color, int alpha)
{
    if (alpha <= 0 || !inRect(x, y)) return;
    if (alpha > 255) alpha = 255;
    uint16_t *p = rectPtr(x, y);
    uint16_t dst = *p;
    int sr = (color >> 11) & 0x1F, sg = (color >> 5) & 0x3F, sb = color & 0x1F;
    int dr = (dst >> 11) & 0x1F, dg = (dst >> 5) & 0x3F, db = dst & 0x1F;
    int r = dr + (sr - dr) * alpha / 255;
    int g = dg + (sg - dg) * alpha / 255;
    int b = db + (sb - db) * alpha / 255;
    *p = (uint16_t)((r << 11) | (g << 5) | b);
}

/* 覆盖缓冲：最大字号 1.8 时单字符最多 11x14 像素，取 12x16 即可覆盖（192B，零动态分配）。 */
#define COV_W 12
#define COV_H 16
static uint8_t s_cov[COV_W * COV_H];

static void fontDrawCharAA(char c, float x, float y, float sx, float sy,
                           uint16_t color, bool flipX)
{
    int index = fontIndex(c);
    if (index < 0 || index >= FONT_GLYPH_COUNT) return;
    if (sx < 0.05f) sx = 0.05f;
    if (sy < 0.5f) sy = 0.5f;
    if (sy > 3.5f) sy = 3.5f;
    /* 整个字形范围都不在当前脏矩形内就跳过（省去覆盖率计算）。 */
    if (y + 7.0f * sy + 2.0f <= (float)s_oy || y >= (float)(s_oy + s_h) ||
        x + 5.0f * sx + 2.0f <= (float)s_ox || x >= (float)(s_ox + s_w)) return;

    int x0 = (int)floorf(x), y0 = (int)floorf(y);
    int w = (int)(5.0f * sx + 2.0f);
    int h = (int)(7.0f * sy + 2.0f);
    if (w > COV_W) w = COV_W;
    if (h > COV_H) h = COV_H;

    /* 逐输出像素累计字形覆盖：点阵块按面积重叠累加，天然亚像素平滑。 */
    for (int i = 0; i < w * h; ++i) s_cov[i] = 0;
    const uint8_t *rows = FONT_BITS[index];
    for (int row = 0; row < 7; ++row) {
        uint8_t bits = rows[row];
        float py0 = y + row * sy;
        int iy0 = (int)floorf(py0) - y0;
        int iy1 = (int)floorf(py0 + sy - 0.0001f) - y0;
        for (int col = 0; col < 5; ++col) {
            if ((bits & (1u << (4 - col))) == 0) continue;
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
            blendAdd565(x0 + ix, y0 + iy, color, s_cov[iy * w + ix]);
        }
    }
}

/* ======================== 鱼缸画面 ======================== */

static const uint16_t COLOR_LABEL = rgb565(45, 105, 130);
static const uint16_t COLOR_BUBBLE = rgb565(70, 145, 185);
static const uint16_t COLOR_BUBBLE_BIG = rgb565(105, 195, 235);
static const uint16_t COLOR_BUBBLE_GLINT = rgb565(200, 245, 255);
static const uint16_t COLOR_WEED = rgb565(30, 130, 85);
static const uint16_t COLOR_WEED_TIP = rgb565(95, 225, 145);

/* ASCII Aquarium 原版鱼种字符串与配色（标点串，非位图） */
static const char *const FISH_STRINGS[] = {
    "><>", ">)))'>", "oO0", "><((( '>", "><(((o>", "><((((>`", ">(')>", ">'>", "~~{o}", "~~(O)"
};
static const uint16_t FISH_COLORS[] = {
    rgb565(80, 200, 120), rgb565(0, 150, 255), rgb565(255, 130, 190),
    rgb565(255, 184, 0), rgb565(90, 200, 210), rgb565(255, 140, 40),
    rgb565(255, 158, 200), rgb565(255, 230, 60), rgb565(200, 130, 255),
    rgb565(120, 255, 215)
};
static const int FISH_SPECIES_COUNT = (int)(sizeof(FISH_STRINGS) / sizeof(FISH_STRINGS[0]));
static const int JELLYFISH_SPECIES = 8;
static const int JELLYFISH_FLUOR_SPECIES = 9;   /* 荧光水母：薄荷青，辉光更强 */
static_assert(FISH_SPECIES_COUNT > JELLYFISH_FLUOR_SPECIES, "fish species table too short");

/* 固定出场阵容：三条鱼 + 紫水母 + 青鱼 + 荧光水母。 */
static const int FISH_LINEUP[AQUARIUM_FISH_MAX] = {3, 1, 6, JELLYFISH_SPECIES, 4, JELLYFISH_FLUOR_SPECIES};

/* 字号：鱼身 1.25 倍、头部(末字符) 1.8 倍；水母伞盖同头部、触须同鱼身。 */
static float charScaleFor(int species, int len, int ci)
{
    (void)species;
    return (ci == len - 1) ? 1.8f : 1.25f;
}

/* 深度亮度：越深越暗，范围约 150~255。 */
static uint16_t shadeColor(uint16_t c, int level)
{
    if (level < 0) level = 0;
    if (level > 256) level = 256;
    int r = (int)(((c >> 11) & 0x1F) * level / 256);
    int g = (int)((((c >> 5) & 0x3F) * level) / 256);
    int b = (int)((c & 0x1F) * level / 256);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* 加色混合：荧光、高光用，只增不减，模拟发光体。 */
static inline void addGlow(int x, int y, int dr, int dg, int db)
{
    if (!inRect(x, y)) return;
    uint16_t *p = rectPtr(x, y);
    uint16_t c = *p;
    int r = (int)((c >> 11) & 0x1F) + dr;
    int g = (int)((c >> 5) & 0x3F) + dg;
    int b = (int)(c & 0x1F) + db;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    *p = (uint16_t)((r << 11) | (g << 5) | b);
}

/* 抗锯齿 alpha 混合：气泡等亚像素图元用。 */
static inline void blendPixel(int x, int y, uint16_t color, int alpha)
{
    if (alpha <= 0 || !inRect(x, y)) return;
    if (alpha > 255) alpha = 255;
    uint16_t *p = rectPtr(x, y);
    uint16_t dst = *p;
    int sr = (color >> 11) & 0x1F, sg = (color >> 5) & 0x3F, sb = color & 0x1F;
    int dr = (dst >> 11) & 0x1F, dg = (dst >> 5) & 0x3F, db = dst & 0x1F;
    int r = dr + (sr - dr) * alpha / 255;
    int g = dg + (sg - dg) * alpha / 255;
    int b = db + (sb - db) * alpha / 255;
    *p = (uint16_t)((r << 11) | (g << 5) | b);
}

/* 珊瑚：简约枝状剪影，根部深、梢部亮，梢头带缓慢呼吸的荧光点。
 * 轻摆：根部固定，摆幅随高度二次增长，节奏与水草相当、相位错开。
 * 全部静态数据 + 确定性绘制（只依赖 lightPhase），随背景脏区补绘一致，零动态分配。 */
struct CoralSeg { int8_t x0, y0, x1, y1; };
static const CoralSeg CORAL_A[] = {   /* 粉珊瑚：双叉分枝 */
    {0,0,0,-9},{0,-9,-4,-16},{0,-9,4,-15},{-4,-16,-7,-21},{-4,-16,-2,-22},{4,-15,7,-20},{4,-15,2,-21}
};
static const CoralSeg CORAL_B[] = {   /* 橙珊瑚：扇形展开 */
    {0,0,0,-7},{0,-7,-5,-13},{0,-7,5,-13},{-5,-13,-8,-18},{5,-13,8,-18},{0,-7,0,-16}
};
static const CoralSeg CORAL_C[] = {   /* 珊瑚红：斜干分枝 */
    {0,0,-2,-8},{-2,-8,-6,-14},{-2,-8,3,-13},{3,-13,6,-19},{-6,-14,-9,-18},{-6,-14,-4,-19}
};
struct CoralDef {
    int baseX, baseY, height;
    const CoralSeg *segs;
    int segCount;
    uint16_t color;
};
static const CoralDef CORALS[] = {
    {62, 225, 22, CORAL_A, 7, rgb565(255, 120, 165)},
    {120, 227, 18, CORAL_B, 6, rgb565(255, 170, 90)},
    {180, 224, 19, CORAL_C, 6, rgb565(255, 105, 125)}
};
static const int CORAL_COUNT = (int)(sizeof(CORALS) / sizeof(CORALS[0]));

static void drawCorals(uint8_t lightPhase)
{
    for (int ci = 0; ci < CORAL_COUNT; ++ci) {
        const CoralDef &c = CORALS[ci];
        /* 粗筛：当前脏矩形不经过珊瑚就直接跳过。 */
        if (c.baseX + 20 < s_ox || c.baseX - 20 >= s_ox + s_w) continue;
        if (c.baseY + 5 < s_oy || c.baseY - c.height - 6 >= s_oy + s_h) continue;

        for (int s = 0; s < c.segCount; ++s) {
            const CoralSeg &sg = c.segs[s];
            int ax = c.baseX + sg.x0, ay = c.baseY + sg.y0;
            int bx = c.baseX + sg.x1, by = c.baseY + sg.y1;
            int steps = abs(bx - ax) > abs(by - ay) ? abs(bx - ax) : abs(by - ay);
            if (steps < 1) steps = 1;
            for (int k = 0; k <= steps; ++k) {
                int px = ax + (bx - ax) * k / steps;
                int py = ay + (by - ay) * k / steps;
                /* 轻摆：慢相位 + 沿高度轻微行波，摆幅随高度二次增长。 */
                int hgt = c.baseY - py;
                if (hgt < 0) hgt = 0;
                int sway = ((int32_t)sinQ14((uint8_t)(lightPhase + ci * 70 + hgt * 3))
                            * (4 * hgt * hgt / (c.height * c.height))) >> 14;
                px += sway;
                if (!inRect(px, py)) continue;
                /* 根深梢亮：亮度随离底高度从 110 渐变到 255。 */
                int level = 110 + hgt * 145 / c.height;
                if (level > 255) level = 255;
                *rectPtr(px, py) = shadeColor(c.color, level);
            }
            /* 枝梢荧光点：只给末端枝段，随光相位缓慢呼吸，位置跟随枝梢轻摆。 */
            if (sg.y1 <= -13) {
                int tipH = -sg.y1;
                int tipSway = ((int32_t)sinQ14((uint8_t)(lightPhase + ci * 70 + tipH * 3))
                               * (4 * tipH * tipH / (c.height * c.height))) >> 14;
                int pulse = 96 + ((int32_t)sinQ14((uint8_t)(lightPhase + ci * 80)) >> 8);
                for (int oy = -2; oy <= 2; ++oy) {
                    for (int ox = -2; ox <= 2; ++ox) {
                        int d2 = ox * ox + oy * oy;
                        if (d2 > 4) continue;
                        int gx = bx + tipSway + ox, gy = by + oy;
                        int strength = (4 - d2) * pulse / 16;
                        addGlow(gx, gy, strength / 6, strength / 10, strength / 6);
                    }
                }
            }
        }
    }
}

class Aquarium
{
public:
    void init()
    {
        m_lightPhase = 0;

        /* 出场位置错开，避免一开始叠在一起；速度交替对冲，画面更有生气。 */
        static const int FISH_X0[AQUARIUM_FISH_MAX] = {62, 168, 108, 196, 46, 130};
        static const int FISH_Y0[AQUARIUM_FISH_MAX] = {96, 78, 142, 118, 168, 176};
        for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
            Fish &f = m_fish[i];
            f.species = FISH_LINEUP[i];
            f.len = (int)strlen(FISH_STRINGS[f.species]);
            float tw = 0.0f;
            for (int j = 0; j < f.len; ++j) tw += 6.0f * charScaleFor(f.species, f.len, j);
            f.textW = (int)(tw + 0.5f);
            f.x = (float)FISH_X0[i] + (float)randRange(-8, 8);
            f.y = (float)FISH_Y0[i] + (float)randRange(-6, 6);
            f.tx = f.x + ((i & 1) ? -40.0f : 40.0f);
            f.ty = f.y + (float)randRange(-20, 20);
            f.vx = ((i & 1) ? -1.0f : 1.0f) * (0.45f + (float)(randNext() % 30) / 100.0f);
            f.vy = (float)(randNext() % 20 - 10) / 100.0f;
            f.speed = (f.species >= JELLYFISH_SPECIES) ? 0.22f
                                                       : (0.55f + (float)(randNext() % 45) / 100.0f);
            f.dir = (i & 1) ? -1.0f : 1.0f;
            f.phase = (uint8_t)randRange(0, 255);
            f.wagPhase = (uint8_t)randRange(0, 255);
            f.wagAmp = 170;
            f.retarget = (uint8_t)randRange(40, 150);
            f.cruiseTimer = (uint8_t)randRange(40, 160);
            f.dartTimer = 0;
            f.brightness = 230;
            f.flip = (i & 1) != 0;
            f.px = f.py = f.pw = f.ph = 0;
        }

        for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
            Bubble &b = m_bubbles[i];
            b.scale = (i < 2) ? 2 : 1;
            b.x = (float)randRange(20, 220);
            b.y = (float)randRange(20, 230);
            b.term = (b.scale == 2) ? 0.42f : 0.20f + (float)(randNext() % 18) / 100.0f;
            b.vy = b.term * 0.4f;
            b.radius = (b.scale == 2) ? 4.6f : 2.2f + (float)(randNext() % 10) / 10.0f;
            b.phase = (uint8_t)randRange(0, 255);
            b.px = b.py = b.pw = b.ph = 0;
        }

        static const int WEED_X[AQUARIUM_WEED_MAX] = {38, 86, 144, 206};
        static const int WEED_H[AQUARIUM_WEED_MAX] = {46, 62, 38, 54};
        for (int i = 0; i < AQUARIUM_WEED_MAX; ++i) {
            Seaweed &weed = m_weeds[i];
            weed.baseX = WEED_X[i];
            weed.height = WEED_H[i];
            weed.phase = (uint8_t)randRange(0, 255);
        }

    }

    void update(bool slowTick)
    {
        /* 慢层（焦散/珊瑚/水草）每 2 帧推进 2 步，视觉速度不变、开销减半。 */
        if (slowTick) m_lightPhase = (uint8_t)(m_lightPhase + 2);

        for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
            Fish &f = m_fish[i];
            const bool jelly = (f.species >= JELLYFISH_SPECIES);

            /* 水母：喷射式脉动——收缩相推进、舒张相滑行，亮度随脉动呼吸。 */
            if (jelly) {
                f.phase = (uint8_t)(f.phase + (f.species == JELLYFISH_FLUOR_SPECIES ? 3 : 2));
                f.wagPhase = (uint8_t)(f.wagPhase + 2);
                int32_t pulse = sinQ14(f.phase);
                float thrust = pulse > 0 ? (float)pulse / 16384.0f : 0.0f;
                f.x += (float)sinQ14((uint8_t)(f.phase / 2)) * 0.30f / 16384.0f;
                f.y -= 0.05f + thrust * 0.24f;
                if (f.y < 34.0f) {
                    f.y = 190.0f;
                    f.x = (float)randRange(24, 210);
                }
                if (f.x < 24.0f) f.x = 24.0f;
                if (f.x > 216.0f) f.x = 216.0f;
                f.brightness = 200 + (int)(((int32_t)sinQ14((uint8_t)(f.phase + 128)) * 32) >> 14);
                f.wagAmp = 192;
                f.dir += ((f.flip ? -1.0f : 1.0f) - f.dir) * 0.10f;
                continue;
            }

            /* 巡航/冲刺状态机：慢游一段后突然加速冲刺，再滑行减速，像真鱼。 */
            if (f.dartTimer > 0) {
                --f.dartTimer;
                if (f.dartTimer == 0) f.cruiseTimer = (uint8_t)randRange(90, 220);
            } else if (f.cruiseTimer > 0) {
                --f.cruiseTimer;
            }
            if (f.dartTimer == 0 && f.cruiseTimer == 0) {
                f.dartTimer = (uint8_t)randRange(14, 26);
                f.tx = (float)randRange(34, 202);
                f.ty = (float)randRange(70, 180);
                float ddx = f.tx - f.x, ddy = f.ty - f.y;
                if (ddx * ddx + ddy * ddy < 3600.0f) {
                    f.tx = 240.0f - f.x + (float)randRange(-24, 24);
                    if (f.tx < 34.0f) f.tx = 34.0f;
                    if (f.tx > 202.0f) f.tx = 202.0f;
                }
                f.retarget = 200;
            }
            const bool dart = f.dartTimer > 0;

            /* 目标点：到达或超时后换一个，避免固定轨迹的机械感。 */
            --f.retarget;
            float dx = f.tx - f.x;
            float dy = f.ty - f.y;
            if (f.retarget == 0 || (dx * dx + dy * dy) < 100.0f) {
                f.tx = (float)randRange(30, 206);
                f.ty = (float)randRange(66, 182);
                f.retarget = (uint8_t)randRange(70, 190);
                dx = f.tx - f.x;
                dy = f.ty - f.y;
            }

            float len = sqrtf(dx * dx + dy * dy);
            if (len < 1.0f) len = 1.0f;
            float cruiseSpeed = dart ? f.speed * 2.2f : f.speed * 0.65f;
            float dvx = dx / len * cruiseSpeed;
            float dvy = dy / len * cruiseSpeed;

            /* 鱼群：近距离分离 + 弱聚合；体型变大，分离半径同步加大。 */
            float sepX = 0.0f, sepY = 0.0f;
            float cohX = 0.0f, cohY = 0.0f;
            int neighbors = 0;
            for (int j = 0; j < AQUARIUM_FISH_MAX; ++j) {
                if (j == i || m_fish[j].species >= JELLYFISH_SPECIES) continue;
                float ox = f.x - m_fish[j].x;
                float oy = f.y - m_fish[j].y;
                float d2 = ox * ox + oy * oy;
                if (d2 < 1936.0f && d2 > 0.01f) {
                    float d = sqrtf(d2);
                    float push = (44.0f - d) / 44.0f * 1.1f;
                    sepX += ox / d * push;
                    sepY += oy / d * push;
                }
                cohX += m_fish[j].x;
                cohY += m_fish[j].y;
                ++neighbors;
            }
            if (neighbors > 0) {
                cohX /= (float)neighbors;
                cohY /= (float)neighbors;
                dvx += sepX + (cohX - f.x) * 0.0018f;
                dvy += sepY + (cohY - f.y) * 0.0018f;
            }

            /* 边界：按半个体宽提前向内转，大鱼不贴边、不"弹墙"。 */
            float margin = f.textW * 0.5f + 10.0f;
            if (f.x < margin) dvx += 0.9f;
            if (f.x > 240.0f - margin) dvx -= 0.9f;
            if (f.y < 66.0f) dvy += 0.7f;
            if (f.y > 178.0f) dvy -= 0.7f;

            /* 速度平滑 + 限速：冲刺转向更果断，巡航更松弛。 */
            float gain = dart ? 0.10f : 0.05f;
            f.vx += (dvx - f.vx) * gain;
            f.vy += (dvy - f.vy) * gain;
            float vlen = sqrtf(f.vx * f.vx + f.vy * f.vy);
            float vmax = dart ? f.speed * 2.6f : f.speed * 1.15f;
            if (vlen > vmax && vlen > 0.001f) {
                f.vx = f.vx / vlen * vmax;
                f.vy = f.vy / vlen * vmax;
                vlen = vmax;
            }
            f.x += f.vx;
            f.y += f.vy;

            /* 摆尾频率跟随推进速度：游得快摆得快，冲刺时幅度更大。 */
            f.wagPhase = (uint8_t)(f.wagPhase + 3 + (int)(vlen * 6.0f));
            int ampTarget = dart ? 240 : 170;
            f.wagAmp = (uint8_t)((int)f.wagAmp + (ampTarget - (int)f.wagAmp) / 8);

            /* 朝向带迟滞判定，dir 平滑追踪目标朝向：
             * 转身时身体先水平压缩成"侧身"，再展开成镜像，不再瞬间翻面。 */
            if (f.vx > 0.12f) f.flip = false;
            else if (f.vx < -0.12f) f.flip = true;
            f.dir += ((f.flip ? -1.0f : 1.0f) - f.dir) * 0.10f;

            /* 越深越暗，像真的沉在水里。 */
            int level = 255 - (int)((f.y - 40.0f) * 0.45f);
            if (level < 150) level = 150;
            if (level > 255) level = 255;
            f.brightness = level;
        }

        if (slowTick) {
            for (int i = 0; i < AQUARIUM_WEED_MAX; ++i) {
                m_weeds[i].phase = (uint8_t)(m_weeds[i].phase + 2);
            }
        }

        for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
            Bubble &b = m_bubbles[i];
            /* 浮力物理：速度向终端速度收敛；大泡更快；上升减压缓慢膨胀。 */
            b.vy += (b.term - b.vy) * 0.03f;
            b.y -= b.vy;
            b.radius += 0.004f;
            if (b.radius > (b.scale == 2 ? 6.0f : 3.6f)) b.radius = (b.scale == 2 ? 6.0f : 3.6f);
            b.phase = (uint8_t)(b.phase + 2 + b.scale);
            /* 摆幅与尺寸相关：小泡轻晃，大泡近乎直上（每帧 <0.1px）。 */
            float swayAmp = 0.5f / b.radius;
            b.x += (float)sinQ14(b.phase) * swayAmp / 16384.0f;
            if (b.y < 22.0f || b.x < 8.0f || b.x > 232.0f) {
                b.y = 224.0f;
                b.x = (float)randRange(14, 226);
                b.vy = b.term * 0.35f;
                b.radius = (b.scale == 2) ? 4.6f : 2.2f + (float)(randNext() % 10) / 10.0f;
                b.phase = (uint8_t)randRange(0, 255);
            }
        }
    }

    /* 把当前脏矩形（s_ox/s_oy/s_w/s_h）对应的画面完整叠画到 s_buf：
     * 背景(水色+海床+焦散+珊瑚+标题) → 鱼/水母(含辉光) → 气泡 → 水草。
     * 各层都按当前矩形裁剪，所以任意一块区域单独重绘都得到一致画面。 */
    void renderCurrentRect()
    {
        paintBackground();

        /* 鱼：亚像素抗锯齿 + 行波摆尾（头稳尾摆）+ 俯仰 + 压缩式转身。 */
        for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
            Fish &f = m_fish[i];
            int qx, qy, qw, qh;
            fishBBox(f, qx, qy, qw, qh);
            if (!boxOverlaps(qx, qy, qw, qh, s_ox, s_oy, s_w, s_h)) continue;
            const bool jelly = (f.species >= JELLYFISH_SPECIES);

            /* 转身压缩：|dir| 从 1 → 0 → 1，身体先收成侧身再展开成镜像。 */
            float squash = fabsf(f.dir);
            if (squash < 0.14f) squash = 0.14f;
            const bool mirror = f.dir < 0.0f;

            int totalW = (int)((float)f.textW * squash + 0.5f);
            const int mx = jelly ? 8 : 4;   /* 宿位余量（与 bbox 计算保持一致的钳制） */
            const int my = jelly ? 14 : 16;
            int dx = (int)f.x - totalW / 2;
            int dy = (int)f.y;
            if (dx < mx) dx = mx;
            if (dy < my) dy = my;
            if (dx + totalW + mx > LCD_WIDTH) dx = LCD_WIDTH - totalW - mx;
            if (dy + 21 + my > LCD_HEIGHT) dy = LCD_HEIGHT - 21 - my;

            float bob = (float)sinQ14(f.phase) * (jelly ? 2.0f : 1.0f) / 16384.0f;

            /* 俯仰：身体沿速度方向倾斜，限幅防止过度变形。 */
            float pitchSlope = 0.0f;
            if (!jelly && fabsf(f.vx) > 0.15f) {
                pitchSlope = f.vy / f.vx;
                if (pitchSlope > 0.22f) pitchSlope = 0.22f;
                if (pitchSlope < -0.22f) pitchSlope = -0.22f;
            }
            const float halfW = f.textW * 0.5f;

            /* 各字符缩放后的横向偏移（未镜像布局），再按朝向映射。 */
            float off[9];
            float adv = 0.0f;
            for (int j = 0; j < f.len; ++j) {
                off[j] = adv;
                adv += 6.0f * (float)charScaleFor(f.species, f.len, j);
            }

            const char *text = FISH_STRINGS[f.species];
            float bellCx = 0.0f, bellCy = 0.0f;
            for (int j = 0; j < f.len; ++j) {
                int ci = mirror ? (f.len - 1 - j) : j;
                int tailDist = mirror ? j : (f.len - 1 - j);
                float sc = charScaleFor(f.species, f.len, ci);
                float sx = sc * squash;
                float sy = sc;
                float w = 6.0f * sc;
                float u = mirror ? (f.textW - off[ci] - w) : off[ci];
                float cx = dx + u * squash;
                float centerU = u + w * 0.5f - halfW;

                /* 行波：相位沿身体传递，头稳尾摆；幅度随字号缩放。 */
                float weight = 0.25f + (f.len > 1 ? (float)tailDist / (float)(f.len - 1) * 0.75f : 0.75f);
                float amp = (float)f.wagAmp / 64.0f * ((float)sc / 2.0f);
                float wave = (float)sinQ14((uint8_t)(f.wagPhase - tailDist * 30)) * amp * weight / 16384.0f;
                float pitch = pitchSlope * centerU;
                if (pitch > 9.0f) pitch = 9.0f;
                if (pitch < -9.0f) pitch = -9.0f;
                float cy = (float)dy + bob + wave + pitch;

                int level = f.brightness;
                if (tailDist == 0) level += 28;
                if (tailDist == f.len - 1) level -= 22;
                if (sinQ14((uint8_t)(f.wagPhase * 2 + j * 45)) > 13000) level += 18;
                if (level < 40) level = 40;
                if (level > 256) level = 256;
                uint16_t color = shadeColor(FISH_COLORS[f.species], level);

                fontDrawCharAA(text[ci], cx, cy, sx, sy, color, mirror);
                if (jelly && ci == f.len - 1) {
                    bellCx = cx + 2.5f * sx;
                    bellCy = cy + 3.5f * sy;
                }
            }

            /* 水母伞盖辉光随脉动呼吸：紫水母柔紫光，荧光水母薄荷青、更亮更大。 */
            if (jelly) {
                const bool fluor = (f.species == JELLYFISH_FLUOR_SPECIES);
                int bcx = (int)bellCx, bcy = (int)bellCy;
                int pulse = (fluor ? 168 : 128)
                          + (((int32_t)sinQ14((uint8_t)(f.phase + 128))) >> 8);
                const int rad = fluor ? 10 : 8;
                const int rad2 = rad * rad;
                for (int oy = -rad; oy <= rad; ++oy) {
                    for (int ox = -rad; ox <= rad; ++ox) {
                        int d2 = ox * ox + oy * oy;
                        if (d2 >= rad2) continue;
                        int fall = rad2 - d2;
                        int strength = fall * fall * pulse / (rad2 * rad2);
                        if (fluor) {
                            addGlow(bcx + ox, bcy + oy,
                                    strength / 72, strength / 30, strength / 44);
                        } else {
                            addGlow(bcx + ox, bcy + oy,
                                    strength / 44, strength / 60, strength / 24);
                        }
                    }
                }
            }
        }

        /* 气泡：抗锯齿圆环 + 左上高光弧 + 近水面淡出。 */
        for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
            Bubble &b = m_bubbles[i];
            int qx, qy, qw, qh;
            bubbleBBox(b, qx, qy, qw, qh);
            if (!boxOverlaps(qx, qy, qw, qh, s_ox, s_oy, s_w, s_h)) continue;
            float r = b.radius;
            int fade = 255;
            if (b.y < 44.0f) {
                fade = (int)((b.y - 20.0f) * 255.0f / 24.0f);
                if (fade < 0) fade = 0;
            }
            uint16_t ring = shadeColor((b.scale == 2) ? COLOR_BUBBLE_BIG : COLOR_BUBBLE, fade);
            uint16_t glint = shadeColor(COLOR_BUBBLE_GLINT, fade);
            int ext = (int)r + 2;
            int cx = (int)b.x, cy = (int)b.y;
            for (int oy = -ext; oy <= ext; ++oy) {
                for (int ox = -ext; ox <= ext; ++ox) {
                    float d = sqrtf((float)(ox * ox + oy * oy));
                    float cov = r + 0.5f - d;
                    if (cov <= 0.0f) continue;
                    if (cov > 1.0f) cov = 1.0f;
                    float band = d - (r - 1.3f);
                    if (band < 0.0f) band = 0.0f;
                    if (band > 1.0f) band = 1.0f;
                    int alpha = (int)(cov * band * 255.0f);
                    blendPixel(cx + ox, cy + oy, ring, alpha);
                }
            }
            /* 高光弧：左上方向的一小段亮弧，玻璃质感。 */
            for (int k = 0; k < 3; ++k) {
                float ang = 2.1f + (float)k * 0.28f;
                float hx = b.x - cosf(ang) * (r - 0.6f);
                float hy = b.y - sinf(ang) * (r - 0.6f);
                blendPixel((int)hx, (int)hy, glint, 230);
            }
        }

        /* 水草：根部固定、梢部大摆，颜色从根部深绿渐变到梢部亮绿，带侧叶。 */
        for (int i = 0; i < AQUARIUM_WEED_MAX; ++i) {
            Seaweed &weed = m_weeds[i];
            int qx, qy, qw, qh;
            weedBBox(weed, qx, qy, qw, qh);
            if (!boxOverlaps(qx, qy, qw, qh, s_ox, s_oy, s_w, s_h)) continue;
            const int baseY = 218;
            int wr = (COLOR_WEED >> 11) & 0x1F, wg = (COLOR_WEED >> 5) & 0x3F, wb = COLOR_WEED & 0x1F;
            int tr = (COLOR_WEED_TIP >> 11) & 0x1F, tg = (COLOR_WEED_TIP >> 5) & 0x3F, tb = COLOR_WEED_TIP & 0x1F;
            for (int seg = 0; seg < weed.height; ++seg) {
                int py = baseY - seg;
                if (py < s_oy || py >= s_oy + s_h) continue;
                int swayAmp = 2 + (seg * 5) / weed.height;
                int sway = ((int32_t)sinQ14((uint8_t)(weed.phase + seg * 3)) * swayAmp) >> 14;
                int px = weed.baseX + sway;
                uint8_t t = (uint8_t)(seg * 255 / weed.height);
                uint16_t c = (uint16_t)((lerp8(wr, tr, t) << 11) | (lerp8(wg, tg, t) << 5) | lerp8(wb, tb, t));
                uint16_t *row = &s_buf[(size_t)(py - s_oy) * (size_t)s_w];
                if (inRect(px, py)) row[px - s_ox] = c;
                if (seg < weed.height / 3 && inRect(px + 1, py)) row[px + 1 - s_ox] = c;
                if ((seg % 5) == 2) {
                    int leafX = px + (((seg / 5) & 1) ? 2 : -1);
                    if (inRect(leafX, py)) row[leafX - s_ox] = c;
                }
            }
        }
    }

    /* 计算本帧脏矩形并逐个渲染刷新：只刷变化区域。 */
    void render(bool slowTick)
    {
        s_dirtyCount = 0;

        /* 鱼：旧位置 ∪ 新位置 */
        for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
            Fish &f = m_fish[i];
            int nx, ny, nw, nh;
            fishBBox(f, nx, ny, nw, nh);
            addMovedRect(f.px, f.py, f.pw, f.ph, nx, ny, nw, nh);
            f.px = nx; f.py = ny; f.pw = nw; f.ph = nh;
        }
        /* 气泡：旧位置 ∪ 新位置 */
        for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
            Bubble &b = m_bubbles[i];
            int nx, ny, nw, nh;
            bubbleBBox(b, nx, ny, nw, nh);
            addMovedRect(b.px, b.py, b.pw, b.ph, nx, ny, nw, nh);
            b.px = nx; b.py = ny; b.pw = nw; b.ph = nh;
        }
        /* 慢层：焦散 / 珊瑚 / 水草 每 2 帧整块更新一次 */
        if (slowTick) {
            addRect(0, 24, LCD_WIDTH, 22);                 /* 水面焦散带 */
            for (int ci = 0; ci < CORAL_COUNT; ++ci) {
                const CoralDef &c = CORALS[ci];
                addRect(c.baseX - 16, c.baseY - c.height - 4, 33, c.height + 8);
            }
            for (int i = 0; i < AQUARIUM_WEED_MAX; ++i) {
                int x, y, w, h;
                weedBBox(m_weeds[i], x, y, w, h);
                addRect(x, y, w, h);
            }
        }

        for (int i = 0; i < s_dirtyCount; ++i) {
            processRect(s_dirty[i].x, s_dirty[i].y, s_dirty[i].w, s_dirty[i].h);
        }
    }

    /* 首帧整屏画完后同步一次记录，避免第一帧把初始位置的旧像素当“无旧框”遗漏。 */
    void resetDirty()
    {
        for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
            Fish &f = m_fish[i];
            fishBBox(f, f.px, f.py, f.pw, f.ph);
        }
        for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
            Bubble &b = m_bubbles[i];
            bubbleBBox(b, b.px, b.py, b.pw, b.ph);
        }
    }

private:
    struct Fish {
        float x, y;
        float tx, ty;
        float vx, vy;
        float speed;
        float dir;             /* 朝向 -1(左)..+1(右)，平滑过渡实现压缩式转身 */
        uint8_t phase;
        uint8_t wagPhase;      /* 摆尾相位，推进速度越快摆得越快 */
        uint8_t wagAmp;        /* 摆尾幅度平滑值（Q8） */
        uint8_t retarget;
        uint8_t cruiseTimer;   /* 巡航剩余帧 */
        uint8_t dartTimer;     /* 冲刺剩余帧 */
        int brightness;
        int species;
        int textW;             /* 满朝向时的总宽度（含头部放大） */
        int len;
        bool flip;             /* 目标朝向（带迟滞） */
        int px, py, pw, ph;    /* 上一帧脏矩形（pw=0 表示尚未记录） */
    };

    struct Bubble {
        float x, y;
        float vy;              /* 当前上浮速度（浮力加速到终端速度） */
        float term;            /* 终端速度，尺寸越大越快 */
        float radius;          /* 当前半径，随上升缓慢膨胀 */
        uint8_t phase;
        int scale;             /* 1 小泡 / 2 大泡 */
        int px, py, pw, ph;    /* 上一帧脏矩形（pw=0 表示尚未记录） */
    };

    struct Seaweed {
        int baseX;
        int height;
        uint8_t phase;
    };

    Fish m_fish[AQUARIUM_FISH_MAX];
    Bubble m_bubbles[AQUARIUM_BUBBLE_MAX];
    Seaweed m_weeds[AQUARIUM_WEED_MAX];

    uint8_t m_lightPhase;      /* 水面焦散/珊瑚荧光共用时钟 */

    /* 各对象外接矩形（必须覆盖其所有绘制像素，含 AA/辉光/摆尾余量）。 */
    static void fishBBox(const Fish &f, int &bx, int &by, int &bw, int &bh)
    {
        const bool jelly = (f.species >= JELLYFISH_SPECIES);
        float squash = fabsf(f.dir);
        if (squash < 0.14f) squash = 0.14f;
        int totalW = (int)((float)f.textW * squash + 0.5f);
        const int mx = jelly ? 8 : 4;      /* 与绘制时的屏幕边距钳制保持一致 */
        const int my = jelly ? 14 : 16;
        int dx = (int)f.x - totalW / 2;
        int dy = (int)f.y;
        if (dx < mx) dx = mx;
        if (dy < my) dy = my;
        if (dx + totalW + mx > LCD_WIDTH) dx = LCD_WIDTH - totalW - mx;
        if (dy + 21 + my > LCD_HEIGHT) dy = LCD_HEIGHT - 21 - my;
        const int pad = jelly ? 10 : 4;    /* 水母辉光半径 10，左右多留 */
        /* 纵向按实际绘制范围收紧：鱼 顶=俯仰+摆尾+字高，底=字高放大；水母含辉光。 */
        const int top = jelly ? 8 : 12;
        const int bottom = jelly ? 20 : 25;
        bx = dx - pad; by = dy - top;
        bw = totalW + 2 * pad; bh = top + bottom;
        if (bx < 0) { bw += bx; bx = 0; }
        if (by < 0) { bh += by; by = 0; }
        if (bx + bw > LCD_WIDTH) bw = LCD_WIDTH - bx;
        if (by + bh > LCD_HEIGHT) bh = LCD_HEIGHT - by;
        if (bw < 0) bw = 0;
        if (bh < 0) bh = 0;
    }

    static void bubbleBBox(const Bubble &b, int &bx, int &by, int &bw, int &bh)
    {
        int cx = (int)b.x, cy = (int)b.y;
        int ext = (int)b.radius + 3;
        bx = cx - ext; by = cy - ext;
        bw = ext * 2 + 1; bh = ext * 2 + 1;
        if (bx < 0) { bw += bx; bx = 0; }
        if (by < 0) { bh += by; by = 0; }
        if (bx + bw > LCD_WIDTH) bw = LCD_WIDTH - bx;
        if (by + bh > LCD_HEIGHT) bh = LCD_HEIGHT - by;
        if (bw < 0) bw = 0;
        if (bh < 0) bh = 0;
    }

    static void weedBBox(const Seaweed &w, int &bx, int &by, int &bw, int &bh)
    {
        /* 实际 x 范围 baseX-7..baseX+8（摆幅 ±6、侧叶 ±2），取 ±8 留 1px 余量。 */
        bx = w.baseX - 8; by = 218 - w.height; bw = 18; bh = w.height + 2;
    }

    /* 背景 = 平滑水色渐变 + 海床暖沙过渡 + 水面焦散 + 珊瑚 + 标题，仅填当前脏矩形。 */
    void paintBackground()
    {
        const int x0 = s_ox, x1 = s_ox + s_w;
        const int y0 = s_oy, y1 = s_oy + s_h;
        for (int py = y0; py < y1; ++py) {
            int t = py * 255 / LCD_HEIGHT;
            int br = 1 + t / 128;
            int bg = 3 + t / 40;
            int bb = 7 + t / 22;
            /* 海床过渡带：190~222 行从水色平滑沉入暖沙色，无生硬分界线。 */
            int sandMix = 0;
            if (py > 190) {
                sandMix = (py - 190) * 256 / 32;
                if (sandMix > 256) sandMix = 256;
                br = br + (4 - br) * sandMix / 256;
                bg = bg + (10 - bg) * sandMix / 256;
                bb = bb + (12 - bb) * sandMix / 256;
            }
            const int causticFade = (py >= 24 && py < 46) ? (46 - py) : 0;
            const bool sandy = (sandMix > 96);
            const int grainAdd = sandMix / 256;
            uint16_t *row = &s_buf[(size_t)(py - y0) * (size_t)s_w];
            int grain = (x0 * 7 + py * 13) % 31;   /* 沙粒：等价于 (px*7+py*13)%31==0，省去除法 */

            for (int px = x0; px < x1; ++px) {
                int r = br, g = bg, b = bb;
                if (sandy && grain == 0) {
                    g += 2 + grainAdd;
                    b += 3 + grainAdd;
                }
                grain += 7;              /* 下一列 (px+1)*7 的余数 */
                if (grain >= 31) grain -= 31;

                if (causticFade > 0) {
                    int s = (int)sinQ14((uint8_t)(px * 11 + m_lightPhase * 2))
                          + (int)sinQ14((uint8_t)(px * 5 - m_lightPhase * 3 + py * 9));
                    if (s > 20000) {
                        int add = ((s - 20000) >> 11) * causticFade / 22;
                        g += add / 2;
                        b += add;
                    }
                }

                if (r > 31) r = 31;
                if (g > 63) g = 63;
                if (b > 31) b = 31;
                row[px - x0] = (uint16_t)((r << 11) | (g << 5) | b);
            }
        }

        drawCorals(m_lightPhase);

        /* 标题（只在 10..20 行），命中脏矩形时按裁剪补绘。 */
        if (y0 < 20 && y1 > 10) {
            fontDrawText("CYBER AQUARIUM", 14, 12, 1, COLOR_LABEL);
            fontDrawText("MODE A", 188, 12, 1, COLOR_LABEL);
        }
    }
};

/* ======================== 屏幕刷新（Adafruit_ST7789） ======================== */

static Aquarium aquarium;

/* 刷一块脏矩形（s_buf 按行连续存 w*h 个 RGB565；Adafruit 在 ESP32 上负责字节交换）。 */
static void flushRect(int x, int y, int w, int h)
{
    tft.startWrite();
    tft.setAddrWindow((uint16_t)x, (uint16_t)y, (uint16_t)w, (uint16_t)h);
    tft.writePixels(s_buf, (uint32_t)w * (uint32_t)h);
    tft.endWrite();
}

/* 渲染并刷新一块屏幕区域；若面积超过缓冲上限则按行自动拆块。 */
static void processRect(int x, int y, int w, int h)
{
    while (h > 0) {
        int maxH = RECT_BUF_PIXELS / w;
        if (maxH < 1) maxH = 1;
        if (maxH > h) maxH = h;
        s_ox = x; s_oy = y; s_w = w; s_h = maxH;
        aquarium.renderCurrentRect();
        flushRect(x, y, w, maxH);
        y += maxH;
        h -= maxH;
    }
}

static uint32_t lastFrameMs = 0;
static uint32_t lastStatMs = 0;
static uint32_t frameCount = 0;
static uint32_t frameIndex = 0;
static uint32_t busyUsAcc = 0;

void setup()
{
    Serial.begin(115200);
    delay(50);

    /* 背光先拉高（GPIO5 与 SPI 默认 SS 复用，先设为输出）。 */
    pinMode(PIN_LCD_BL, OUTPUT);
    digitalWrite(PIN_LCD_BL, HIGH);

    /* 严格按可显示测试例程的顺序与参数：显式绑定 SCK/MOSI、MODE3、旋转 1。
     * （旧版未绑定 SPI 引脚、用了默认 MODE0、40MHz 过高，导致屏只亮背光不显示。） */
    SPI.begin(PIN_LCD_SCK, -1, PIN_LCD_MOSI, -1);
    SPI.setFrequency(LCD_SPI_HZ);
    tft.init(240, 240, SPI_MODE3);
    tft.setRotation(LCD_ROTATION);
    tft.setSPISpeed(LCD_SPI_HZ);
    tft.fillScreen(0x0000);

    Serial.printf("[MEM] SRAM=%lu Flash=%lu freeHeap=%u rectBuf=%u spi=%lu rot=%d\n",
                  (unsigned long)HW_RAM_BYTES, (unsigned long)HW_FLASH_BYTES,
                  (unsigned)ESP.getFreeHeap(), (unsigned)RECT_BYTES,
                  (unsigned long)LCD_SPI_HZ, (int)LCD_ROTATION);

    aquarium.init();
    /* 开机先整屏画一帧（自动按行拆块），之后每帧只刷脏矩形。 */
    processRect(0, 0, LCD_WIDTH, LCD_HEIGHT);
    aquarium.resetDirty();

    lastFrameMs = millis();
    lastStatMs = lastFrameMs;
    Serial.println("[OK] Cyber Aquarium (display only, dirty-rect) ready");
}

void loop()
{
    const uint32_t now = millis();

    if (now - lastFrameMs >= FRAME_PERIOD_MS) {
        lastFrameMs += FRAME_PERIOD_MS;
        if (now - lastFrameMs > FRAME_PERIOD_MS) lastFrameMs = now;

        const bool slowTick = ((frameIndex & 1u) == 0);  /* 慢层 15Hz 更新，动画速率不变 */
        const uint32_t t0 = micros();
        aquarium.update(slowTick);
        aquarium.render(slowTick);
        busyUsAcc += (uint32_t)(micros() - t0);
        ++frameIndex;
        ++frameCount;
    }

    if (now - lastStatMs >= 2000) {
        unsigned long elapsed = (unsigned long)(now - lastStatMs);
        unsigned long fps = (unsigned long)frameCount * 1000UL / elapsed;
        unsigned long workUs = frameCount ? (busyUsAcc / frameCount) : 0;
        Serial.printf("[STAT] fps=%lu work=%luus freeHeap=%u minFreeHeap=%u\n",
                      fps, workUs, (unsigned int)ESP.getFreeHeap(),
                      (unsigned int)ESP.getMinFreeHeap());
        frameCount = 0;
        busyUsAcc = 0;
        lastStatMs = now;
    }
}
