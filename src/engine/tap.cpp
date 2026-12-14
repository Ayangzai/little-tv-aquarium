#include "tap.h"

#include <stdlib.h>

#include "config.h"

void TapDetector::init()
{
    m_lastAx = m_lastAy = m_lastAz = 0;
    m_hasLast = false;
    m_state = IDLE;
    m_burstStart = 0;
    m_lastSpikeMs = 0;
    m_peak = 0;
    m_lastPeak = 0;
    m_overMax = false;
    m_lastTapMs = 0;
    m_pending = false;
    m_shakeActive = false;
}

void TapDetector::feed(int16_t ax, int16_t ay, int16_t az, uint32_t nowMs)
{
    if (!m_hasLast) {
        m_lastAx = ax; m_lastAy = ay; m_lastAz = az;
        m_hasLast = true;
        return;
    }

    int32_t j = abs((int32_t)ax - m_lastAx)
              + abs((int32_t)ay - m_lastAy)
              + abs((int32_t)az - m_lastAz);
    m_lastAx = ax; m_lastAy = ay; m_lastAz = az;

    const bool spike = j > TAP_SPIKE_THRESHOLD;

    switch (m_state) {
    case IDLE:
        if (spike && !m_shakeActive) {
            m_state = BURST;
            m_burstStart = nowMs;
            m_lastSpikeMs = nowMs;
            m_peak = j;
            m_overMax = j > TAP_MAX_JERK;
        }
        break;

    case BURST:
        if (spike) {
            m_lastSpikeMs = nowMs;
            if (j > m_peak) m_peak = j;
            if (j > TAP_MAX_JERK) m_overMax = true;
        }
        /* 超阈值样本拖太长 → 是摇晃/搬动，不是敲击。 */
        if (nowMs - m_burstStart > TAP_BURST_MS) {
            m_state = IDLE;
            break;
        }
        if (!spike && nowMs - m_lastSpikeMs >= 8) {
            m_state = QUIET;   /* 冲击结束，进入回落观察 */
        }
        break;

    case QUIET:
        if (spike) {
            /* 余振再起：仍在短促窗口内且未超限则并回 BURST，否则作废。 */
            if (nowMs - m_burstStart <= TAP_BURST_MS && j <= TAP_MAX_JERK) {
                m_state = BURST;
                m_lastSpikeMs = nowMs;
                if (j > m_peak) m_peak = j;
            } else {
                m_state = IDLE;
            }
            break;
        }
        if (nowMs - m_lastSpikeMs >= TAP_QUIET_MS) {
            /* 安静期满：一次完整短促冲击成立。 */
            m_lastPeak = m_peak;
            bool ok = !m_overMax && !m_shakeActive && !m_pending
                   && (m_lastTapMs == 0 || nowMs - m_lastTapMs >= TAP_COOLDOWN_MS);
            if (ok) {
                m_pending = true;
                m_lastTapMs = nowMs;
            }
            m_state = IDLE;
        }
        break;
    }
}

bool TapDetector::consumeTap()
{
    bool tap = m_pending;
    m_pending = false;
    return tap;
}
