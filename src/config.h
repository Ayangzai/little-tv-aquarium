#pragma once

#include <stdint.h>

/* ---------- 显示 ---------- */
#define LCD_WIDTH             240
#define LCD_HEIGHT            240
#define PIN_LCD_SCK           18
#define PIN_LCD_MOSI          23
#define PIN_LCD_DC            2
#define PIN_LCD_RES           4
#define PIN_LCD_BL            5
#define LCD_SPI_HZ            40000000L

/* ---------- SD（留给后续虚拟人模式，本阶段不用） ---------- */
#define PIN_SD_MISO           26
#define PIN_SD_MOSI           13
#define PIN_SD_CLK            14
#define PIN_SD_CS             15

/* ---------- MPU6050 ---------- */
#define PIN_MPU_SDA           32
#define PIN_MPU_SCL           33
#define MPU7BIT_ADDR          0x69   /* AD0 接 3V3，原理图核对结果 */

/* ---------- 其他 ---------- */
#define PIN_RGB_LED           27

/* ---------- 引擎 ---------- */
#define FRAME_PERIOD_MS       25     /* 40 FPS 节拍 */
#define DIRTY_RECT_MAX        16
#define GLYPH_MAX_W           12
#define GLYPH_MAX_H           12

/* ---------- 鱼缸对象池 ---------- */
#define AQUARIUM_FISH_MAX     6
#define AQUARIUM_BUBBLE_MAX   12
#define AQUARIUM_RIPPLE_MAX   3
#define AQUARIUM_WEED_MAX     4
#define AQUARIUM_FOOD_MAX     6

/* ---------- 敲击喂食检测（±4g，8192 LSB/g；初值待实物标定） ---------- */
#define TAP_POLL_MS           2      /* 500Hz 独立采样节拍 */
#define TAP_SPIKE_THRESHOLD   1250   /* 单步 jerk 起爆 ≈0.15g/2ms */
#define TAP_MAX_JERK          24000  /* 幅度上限 ≈3g/2ms，超过判为磕碰 */
#define TAP_BURST_MS          30     /* 超阈值样本须集中在此窗口内 */
#define TAP_QUIET_MS          60     /* 起爆后须在此时间内回落安静 */
#define TAP_COOLDOWN_MS       2000   /* 两次喂食最小间隔 */

/* ---------- 颜色（RGB565） ---------- */
inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
