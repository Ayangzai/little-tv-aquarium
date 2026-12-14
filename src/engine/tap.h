#pragma once

#include <stdint.h>

/* 敲击检测器：500Hz 独立采样，与 40FPS 渲染解耦。
 * 判定五层：起爆阈值 → 短促形态 → 幅度上限 → 冷却 → 摇晃互斥。
 * 阈值在 config.h，实物到货后按串口峰值输出标定。 */
class TapDetector
{
public:
    void init();

    /* 每 TAP_POLL_MS 喂一个原始加速度样本。 */
    void feed(int16_t ax, int16_t ay, int16_t az, uint32_t nowMs);

    /* 摇晃能量窗口活跃时抑制敲击判定（摇设备不喂食）。 */
    void setShakeActive(bool active) { m_shakeActive = active; }

    /* 取走一次已确认的敲击事件（最多缓存一个）。 */
    bool consumeTap();

    /* 最近一次冲击峰值 jerk，供串口标定。 */
    int32_t lastPeak() const { return m_lastPeak; }

private:
    int16_t m_lastAx, m_lastAy, m_lastAz;
    bool m_hasLast;

    /* 冲击状态机：idle → burst（超阈值集中期）→ quiet（回落观察期）。 */
    enum State { IDLE, BURST, QUIET };
    State m_state;
    uint32_t m_burstStart;
    uint32_t m_lastSpikeMs;
    int32_t m_peak;
    int32_t m_lastPeak;
    bool m_overMax;          /* 冲击超幅度上限，本次作废 */

    uint32_t m_lastTapMs;    /* 冷却计时 */
    bool m_pending;
    bool m_shakeActive;
};
