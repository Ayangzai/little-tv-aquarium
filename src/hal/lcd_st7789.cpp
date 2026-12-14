#include "lcd_st7789.h"

#include <Arduino.h>
#include <SPI.h>

#include "config.h"

/* VSPI：SCK=18, MOSI=23；12P 屏无 MISO，CS 硬接地。 */
static SPIClass lcdSPI(VSPI);

static void writeCommand(uint8_t cmd)
{
    digitalWrite(PIN_LCD_DC, LOW);
    lcdSPI.transfer(cmd);
    digitalWrite(PIN_LCD_DC, HIGH);
}

static void writeData(uint8_t data)
{
    lcdSPI.transfer(data);
}

static void writeCommandData(uint8_t cmd, const uint8_t *data, uint8_t len)
{
    writeCommand(cmd);
    for (uint8_t i = 0; i < len; ++i) {
        writeData(data[i]);
    }
}

static void setAddressWindow(int x, int y, int w, int h)
{
    writeCommand(0x2A); /* CASET */
    writeData((uint8_t)(x >> 8));
    writeData((uint8_t)(x & 0xFF));
    writeData((uint8_t)((x + w - 1) >> 8));
    writeData((uint8_t)((x + w - 1) & 0xFF));

    writeCommand(0x2B); /* RASET */
    writeData((uint8_t)(y >> 8));
    writeData((uint8_t)(y & 0xFF));
    writeData((uint8_t)((y + h - 1) >> 8));
    writeData((uint8_t)((y + h - 1) & 0xFF));
}

void lcdInit()
{
    pinMode(PIN_LCD_DC, OUTPUT);
    pinMode(PIN_LCD_RES, OUTPUT);
    digitalWrite(PIN_LCD_DC, HIGH);

    digitalWrite(PIN_LCD_RES, HIGH);
    delay(10);
    digitalWrite(PIN_LCD_RES, LOW);
    delay(10);
    digitalWrite(PIN_LCD_RES, HIGH);
    delay(120);

    lcdSPI.begin(PIN_LCD_SCK, -1, PIN_LCD_MOSI, -1);
    lcdSPI.setFrequency(LCD_SPI_HZ);
    lcdSPI.setBitOrder(MSBFIRST);
    lcdSPI.setDataMode(SPI_MODE0);

    writeCommand(0x11); /* SLPOUT */
    delay(120);

    static const uint8_t porctrl[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
    writeCommandData(0xB2, porctrl, sizeof(porctrl));
    writeCommandData(0xB7, (const uint8_t[]){0x35}, 1);
    writeCommandData(0xBB, (const uint8_t[]){0x19}, 1);
    writeCommandData(0xC0, (const uint8_t[]){0x2C}, 1);
    writeCommandData(0xC2, (const uint8_t[]){0x01}, 1);
    writeCommandData(0xC3, (const uint8_t[]){0x12}, 1);
    writeCommandData(0xC4, (const uint8_t[]){0x20}, 1);
    writeCommandData(0xC6, (const uint8_t[]){0x0F}, 1);
    writeCommandData(0xD0, (const uint8_t[]){0xA4, 0xA1}, 2);

    static const uint8_t pvgamma[] = {
        0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F,
        0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23
    };
    static const uint8_t nvgamma[] = {
        0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F,
        0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23
    };
    writeCommandData(0xE0, pvgamma, sizeof(pvgamma));
    writeCommandData(0xE1, nvgamma, sizeof(nvgamma));

    writeCommandData(0x3A, (const uint8_t[]){0x55}, 1); /* RGB565 */
    writeCommandData(0x36, (const uint8_t[]){0x00}, 1); /* MADCTL */
    writeCommand(0x21);                                  /* INVON */
    writeCommand(0x29);                                  /* DISPON */
    delay(120);
}

void lcdFlushRect(int x, int y, int w, int h, const uint16_t *fb)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_WIDTH)  w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;
    if (w <= 0 || h <= 0) return;

    setAddressWindow(x, y, w, h);
    writeCommand(0x2C); /* RAMWR */

    for (int row = 0; row < h; ++row) {
        uint8_t *src = (uint8_t *)(fb + (size_t)(y + row) * LCD_WIDTH + x);
        lcdSPI.transferBytes(src, nullptr, (uint32_t)w * 2);
    }
}
