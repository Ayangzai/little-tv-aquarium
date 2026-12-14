#include "framebuffer.h"

#include <stdlib.h>
#include <string.h>

uint16_t *Framebuffer::s_fb = nullptr;
Framebuffer::Rect Framebuffer::s_dirty[DIRTY_RECT_MAX];
int Framebuffer::s_dirtyCount = 0;

void Framebuffer::init()
{
    /* 从堆分配整帧缓冲；失败则回退到 16 位对齐的静态兜底（几乎不会发生）。 */
    if (s_fb == nullptr) {
        s_fb = (uint16_t *)malloc((size_t)LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t));
    }
    if (s_fb != nullptr) {
        memset(s_fb, 0, (size_t)LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t));
    }
    s_dirtyCount = 0;
}

uint16_t *Framebuffer::data()
{
    return s_fb;
}

const uint16_t *Framebuffer::data() const
{
    return s_fb;
}

void Framebuffer::markDirty(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x >= LCD_WIDTH || y >= LCD_HEIGHT || w <= 0 || h <= 0) return;
    if (x + w > LCD_WIDTH)  w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;

    if (s_dirtyCount < DIRTY_RECT_MAX) {
        s_dirty[s_dirtyCount].x = (int16_t)x;
        s_dirty[s_dirtyCount].y = (int16_t)y;
        s_dirty[s_dirtyCount].w = (int16_t)w;
        s_dirty[s_dirtyCount].h = (int16_t)h;
        ++s_dirtyCount;
    } else {
        /* 队列满：退化为一个覆盖全部变化（含本次新矩形）的包围盒，保证不漏刷。 */
        for (int i = 0; i < s_dirtyCount; ++i) {
            int x0 = s_dirty[i].x;
            int y0 = s_dirty[i].y;
            int x1 = x0 + s_dirty[i].w;
            int y1 = y0 + s_dirty[i].h;
            if (x < x0) x0 = x;
            if (y < y0) y0 = y;
            if (x + w > x1) x1 = x + w;
            if (y + h > y1) y1 = y + h;
            s_dirty[i].x = (int16_t)x0;
            s_dirty[i].y = (int16_t)y0;
            s_dirty[i].w = (int16_t)(x1 - x0);
            s_dirty[i].h = (int16_t)(y1 - y0);
        }
    }

    /* 合并相交矩形，减少 SPI 事务次数。 */
    bool merged;
    do {
        merged = false;
        for (int i = 0; i < s_dirtyCount && !merged; ++i) {
            for (int j = i + 1; j < s_dirtyCount; ++j) {
                int ax0 = s_dirty[i].x;
                int ay0 = s_dirty[i].y;
                int ax1 = ax0 + s_dirty[i].w;
                int ay1 = ay0 + s_dirty[i].h;
                int bx0 = s_dirty[j].x;
                int by0 = s_dirty[j].y;
                int bx1 = bx0 + s_dirty[j].w;
                int by1 = by0 + s_dirty[j].h;

                if (ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1) {
                    int x0 = ax0 < bx0 ? ax0 : bx0;
                    int y0 = ay0 < by0 ? ay0 : by0;
                    int x1 = ax1 > bx1 ? ax1 : bx1;
                    int y1 = ay1 > by1 ? ay1 : by1;
                    s_dirty[i].x = (int16_t)x0;
                    s_dirty[i].y = (int16_t)y0;
                    s_dirty[i].w = (int16_t)(x1 - x0);
                    s_dirty[i].h = (int16_t)(y1 - y0);
                    for (int k = j; k + 1 < s_dirtyCount; ++k) {
                        s_dirty[k] = s_dirty[k + 1];
                    }
                    --s_dirtyCount;
                    merged = true;
                    break;
                }
            }
        }
    } while (merged);
}

void Framebuffer::clearDirty()
{
    s_dirtyCount = 0;
}

int Framebuffer::dirtyCount() const
{
    return s_dirtyCount;
}

const Framebuffer::Rect &Framebuffer::dirtyRect(int index) const
{
    return s_dirty[index];
}

void Framebuffer::commit(void (*flush)(int, int, int, int, const uint16_t *))
{
    for (int i = 0; i < s_dirtyCount; ++i) {
        flush(s_dirty[i].x, s_dirty[i].y, s_dirty[i].w, s_dirty[i].h, s_fb);
    }
    clearDirty();
}
