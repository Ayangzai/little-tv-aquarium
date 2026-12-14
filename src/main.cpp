#include <Arduino.h>

#include "config.h"
#include "hal/backlight.h"
#include "hal/lcd_st7789.h"
#include "hal/mpu6050.h"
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

static uint32_t lastTapPollMs = 0;
static uint32_t lastFrameMs = 0;
static uint32_t lastStatMs = 0;
static uint32_t frameCount = 0;
static int lastDirtyCount = 0;

static void flushRect(int x, int y, int w, int h, const uint16_t *data)
{
    lcdFlushRect(x, y, w, h, data);
}

void setup()
{
    Serial.begin(115200);
    delay(50);

    animInit();
    glyphInit();
    gesture.init();
    tap.init();
    fb.init();

    lcdInit();
    backlightInit();
    if (!mpuInit()) {
        Serial.println("[WARN] MPU6050 init failed, tilt/shake disabled");
    }

    aquarium.init(fb);
    lastFrameMs = millis();
    lastTapPollMs = lastFrameMs;
    lastStatMs = lastFrameMs;
    Serial.println("[OK] Cyber Aquarium ready");
    Serial.println("[HINT] tilt = parallax, shake = burst, tap = feed");
}

void loop()
{
    const uint32_t now = millis();

    /* 敲击检测独立 500Hz 采样：冲击仅 5~20ms，帧节拍会漏检。 */
    int16_t ax = 0, ay = 0, az = 0;
    bool haveSample = false;
    if (now - lastTapPollMs >= TAP_POLL_MS) {
        lastTapPollMs = now;
        haveSample = mpuReadAccel(&ax, &ay, &az);
        if (haveSample) {
            tap.setShakeActive(gesture.shakeActive());
            tap.feed(ax, ay, az, now);
        }
    }

    if (now - lastFrameMs >= FRAME_PERIOD_MS) {
        lastFrameMs += FRAME_PERIOD_MS;
        if (now - lastFrameMs > FRAME_PERIOD_MS) lastFrameMs = now;

        if (!haveSample) haveSample = mpuReadAccel(&ax, &ay, &az);
        if (haveSample) {
            gesture.feed(ax, ay, az, now);
        }

        GestureEvent event = gesture.consume();
        if (tap.consumeTap()) event = GESTURE_TAP;   /* 敲击优先响应喂食 */

        aquarium.update(now, gesture.tiltX(), event);
        aquarium.render(fb);

        lastDirtyCount = fb.dirtyCount();
        fb.commit(flushRect);
        backlightUpdate(now);
        ++frameCount;
    }

    if (now - lastStatMs >= 2000) {
        unsigned long elapsed = (unsigned long)(now - lastStatMs);
        unsigned long fps = (unsigned long)frameCount * 1000UL / elapsed;
        Serial.printf("[STAT] fps=%lu dirtyRects=%d freeHeap=%u\n",
                      fps, lastDirtyCount, (unsigned int)ESP.getFreeHeap());
        frameCount = 0;
        lastStatMs = now;
    }
}
