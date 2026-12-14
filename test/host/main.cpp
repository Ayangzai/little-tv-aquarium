/* PC 端逻辑自测：不编译 HAL，不连接硬件，只验证渲染/动画/手势代码。 */
#include <cmath>
#include <cstdio>

#include "config.h"
#include "engine/anim_math.h"
#include "engine/framebuffer.h"
#include "engine/gesture.h"
#include "engine/glyph.h"
#include "engine/tap.h"
#include "modes/mode_aquarium.h"

static Framebuffer fb;
static Aquarium aquarium;
static Gesture gesture;
static TapDetector tap;

static const int TOTAL_FRAMES = 180;

static void writeRGB24(FILE *fp, const uint16_t *data)
{
    static unsigned char rgb[LCD_WIDTH * LCD_HEIGHT * 3];
    for (int i = 0; i < LCD_WIDTH * LCD_HEIGHT; ++i) {
        uint16_t c = data[i];
        rgb[i * 3 + 0] = (unsigned char)(((c >> 11) & 0x1F) << 3);
        rgb[i * 3 + 1] = (unsigned char)(((c >> 5) & 0x3F) << 2);
        rgb[i * 3 + 2] = (unsigned char)((c & 0x1F) << 3);
    }
    fwrite(rgb, 1, sizeof(rgb), fp);
}

static void dumpPPM(const char *path, const uint16_t *data)
{
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) {
        printf("cannot open %s\n", path);
        return;
    }
    fprintf(fp, "P6\n%d %d\n255\n", LCD_WIDTH, LCD_HEIGHT);
    writeRGB24(fp, data);
    fclose(fp);
    printf("wrote %s\n", path);
}

int main()
{
    animInit();
    glyphInit();
    gesture.init();
    tap.init();
    fb.init();
    aquarium.init(fb);

    const int dumpFrames[4] = {0, 40, 70, 125};
    uint32_t now = 0;
    int tapCount = 0;

    FILE *bin = fopen("frames.bin", "wb");
    if (bin == nullptr) {
        printf("cannot open frames.bin\n");
        return 1;
    }

    for (int frame = 0; frame < TOTAL_FRAMES; ++frame) {
        now += FRAME_PERIOD_MS;

        /* 轻微倾斜 + 两次晃动，让动图里能看到涟漪与鱼群反应。 */
        double t = (double)frame * 0.05;
        int16_t ax = (int16_t)(sin(t) * 1500.0);
        if ((frame >= 60 && frame <= 63) || (frame >= 135 && frame <= 138)) {
            ax = (int16_t)(ax + 12000);
        }

        /* 500Hz 子采样喂敲击检测器：frame 30/120 注入短促敲击，
         * frame 150 注入超幅度磕碰（应被防误触层拒绝）。 */
        for (int k = 0; k < 12; ++k) {
            uint32_t subMs = now - 24 + (uint32_t)(k * 2);
            double ts = (double)(frame * 12 + k) * (0.05 / 12.0);
            int32_t sax = (int32_t)(sin(ts) * 1500.0) + (k % 3 - 1) * 20;
            if ((frame >= 60 && frame <= 63) || (frame >= 135 && frame <= 138)) {
                sax += 12000;
            }
            if ((frame == 30 || frame == 120) && (k == 2 || k == 3)) {
                sax += 2600;   /* ≈0.32g 冲击，2 个样本短促脉冲 */
            }
            if (frame == 150 && (k == 2 || k == 3)) {
                sax += 28000;  /* 超上限磕碰，应作废不喂食 */
            }
            tap.setShakeActive(gesture.shakeActive());
            tap.feed((int16_t)sax, 0, 8192, subMs);
        }

        gesture.feed(ax, 0, 8192, now);

        GestureEvent event = gesture.consume();
        if (tap.consumeTap()) {
            event = GESTURE_TAP;
            ++tapCount;
            printf("tap confirmed at frame %d (peak jerk=%d)\n", frame, tap.lastPeak());
        }
        aquarium.update(now, gesture.tiltX(), event);
        aquarium.render(fb);

        writeRGB24(bin, fb.data());

        for (int k = 0; k < 4; ++k) {
            if (frame == dumpFrames[k]) {
                char path[160];
                snprintf(path, sizeof(path), "frame_%03d.ppm", frame);
                dumpPPM(path, fb.data());
            }
        }
        fb.clearDirty();
    }

    fclose(bin);
    printf("host test OK: %d frames, taps=%d (expect 2), dirty rects=%d, glyphs=%d\n",
           TOTAL_FRAMES, tapCount, fb.dirtyCount(), GLYPH_COUNT);
    return (tapCount == 2) ? 0 : 1;
}
