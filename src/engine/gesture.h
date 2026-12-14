#pragma once

#include <stdint.h>

enum GestureEvent {
    GESTURE_NONE = 0,
    GESTURE_SHAKE,
    GESTURE_DOUBLE_SHAKE,
    GESTURE_TAP           /* 敲击喂食（由 TapDetector 产生） */
};

/* MPU6050 姿态解析：倾斜归一化 + 晃动能量检测 + 双击晃动识别。
   本阶段只用于鱼缸交互，双击事件仅打印，不触发模式切换。 */
class Gesture
{
public:
    void init();

    void feed(int16_t ax, int16_t ay, int16_t az, uint32_t nowMs);
    GestureEvent consume();

    /* -1.0 ~ 1.0，左右倾斜。 */
    float tiltX() const { return m_tiltX; }

    /* 摇晃后互斥保持期活跃，敲击判定需避让。 */
    bool shakeActive() const { return m_shakeHoldMs > 0; }

private:
    float m_tiltX;
    int16_t m_lastAx, m_lastAy, m_lastAz;
    bool m_hasLast;
    uint32_t m_windowStart;
    uint32_t m_lastShakeMs;
    uint32_t m_prevShakeMs;
    int32_t m_energy;
    uint16_t m_shakeHoldMs;  /* 摇晃后互斥保持期（毫秒） */
    GestureEvent m_pending;
};
