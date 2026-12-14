#include "gesture.h"

#include <stdlib.h>

#include "config.h"

/* 能量阈值按 200ms 窗口累计原始加速度差分，需实物标定。 */
static const uint32_t WINDOW_MS = 200;
static const int32_t SHAKE_ENERGY_THRESHOLD = 40000;
static const uint32_t DOUBLE_SHAKE_MIN_GAP = 200;
static const uint32_t DOUBLE_SHAKE_MAX_GAP = 800;

void Gesture::init()
{
    m_tiltX = 0.0f;
    m_lastAx = m_lastAy = m_lastAz = 0;
    m_hasLast = false;
    m_windowStart = 0;
    m_lastShakeMs = 0;
    m_prevShakeMs = 0;
    m_energy = 0;
    m_shakeHoldMs = 0;
    m_pending = GESTURE_NONE;
}

void Gesture::feed(int16_t ax, int16_t ay, int16_t az, uint32_t nowMs)
{
    if (m_shakeHoldMs > FRAME_PERIOD_MS) m_shakeHoldMs -= FRAME_PERIOD_MS;
    else m_shakeHoldMs = 0;
    /* 左右倾斜：ax 在 ±4g 量程下约 ±8192/g，低通后归一化（与旧 ±2g 观感一致）。 */
    float target = (float)ax / 8192.0f;
    if (target > 1.0f) target = 1.0f;
    if (target < -1.0f) target = -1.0f;
    m_tiltX += (target - m_tiltX) * 0.08f;

    if (m_hasLast) {
        int32_t dx = (int32_t)ax - m_lastAx;
        int32_t dy = (int32_t)ay - m_lastAy;
        int32_t dz = (int32_t)az - m_lastAz;
        m_energy += abs(dx) + abs(dy) + abs(dz);
    }
    m_lastAx = ax;
    m_lastAy = ay;
    m_lastAz = az;
    m_hasLast = true;

    if (m_windowStart == 0) m_windowStart = nowMs;
    if (nowMs - m_windowStart < WINDOW_MS) return;

    if (m_energy > SHAKE_ENERGY_THRESHOLD) {
        m_pending = GESTURE_SHAKE;
        m_prevShakeMs = m_lastShakeMs;
        m_lastShakeMs = nowMs;
        m_shakeHoldMs = 600;   /* 摇晃后 600ms 内抑制敲击判定 */

        uint32_t gap = m_lastShakeMs - m_prevShakeMs;
        if (m_prevShakeMs != 0 && gap >= DOUBLE_SHAKE_MIN_GAP && gap <= DOUBLE_SHAKE_MAX_GAP) {
            m_pending = GESTURE_DOUBLE_SHAKE;
            m_lastShakeMs = 0; /* 防止第三次抖动再次组成双击 */
        }
    }

    m_energy = 0;
    m_windowStart = nowMs;
}

GestureEvent Gesture::consume()
{
    GestureEvent event = m_pending;
    m_pending = GESTURE_NONE;
    return event;
}
