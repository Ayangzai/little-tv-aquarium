#pragma once

#include <stdint.h>

#include "config.h"

/* 单 RGB565 帧缓冲 + 固定长度脏矩形队列；全程零动态分配。 */
class Framebuffer
{
public:
    struct Rect {
        int16_t x, y, w, h;
    };

    void init();
    uint16_t *data();
    const uint16_t *data() const;

    void markDirty(int x, int y, int w, int h);
    void clearDirty();
    int dirtyCount() const;
    const Rect &dirtyRect(int index) const;

    /* flush(x, y, w, h, 完整帧缓冲首地址) */
    void commit(void (*flush)(int, int, int, int, const uint16_t *));

private:
    static uint16_t s_fb[LCD_WIDTH * LCD_HEIGHT];
    static Rect s_dirty[DIRTY_RECT_MAX];
    static int s_dirtyCount;
};
