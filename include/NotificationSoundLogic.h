#pragma once

#include <stdint.h>

#include "NodeStatus.h"

// Pure notification-sound logic — no Arduino dependencies, native-testable.
// Implements docs/sdd/notification-sounds-sdd.md:
// - sounds only on real event TRANSITIONS (never repeating while a level persists)
// - per-event cooldown
// - night quiet window (UTC-based, since firmware has no timezone database;
//   22:00-07:00 local Brazil == 01:00-10:00 UTC, configured in minutes-UTC)
// - deferral while external (Nelson-commanded) audio plays, expiring after 30 s
// - nothing fires before boot completes

enum class NotifyEvent {
    None,
    BootOk,
    AlertEnv,
    AlertSensor,
    ConnectivityLost,
    ConnectivityRecovered
};

struct NotifyEventTimes {
    // Frequency/duration/gap per step, up to 3 steps per melody.
    uint16_t freqHz[3];
    uint16_t durationMs[3];
    uint16_t gapMs[3];
    uint8_t steps = 0;
};

inline NotifyEventTimes melodyFor(NotifyEvent event) {
    NotifyEventTimes m;
    switch (event) {
        case NotifyEvent::BootOk:
            m.steps = 2;
            m.freqHz[0] = 880; m.durationMs[0] = 120; m.gapMs[0] = 80;
            m.freqHz[1] = 1175; m.durationMs[1] = 140; m.gapMs[1] = 0;
            break;
        case NotifyEvent::AlertEnv:
            m.steps = 3;
            m.freqHz[0] = 660; m.durationMs[0] = 150; m.gapMs[0] = 100;
            m.freqHz[1] = 660; m.durationMs[1] = 150; m.gapMs[1] = 100;
            m.freqHz[2] = 660; m.durationMs[2] = 150; m.gapMs[2] = 0;
            break;
        case NotifyEvent::AlertSensor:
            m.steps = 2;
            m.freqHz[0] = 440; m.durationMs[0] = 200; m.gapMs[0] = 80;
            m.freqHz[1] = 330; m.durationMs[1] = 200; m.gapMs[1] = 0;
            break;
        case NotifyEvent::ConnectivityLost:
            m.steps = 1;
            m.freqHz[0] = 330; m.durationMs[0] = 400; m.gapMs[0] = 0;
            break;
        case NotifyEvent::ConnectivityRecovered:
            m.steps = 2;
            m.freqHz[0] = 440; m.durationMs[0] = 120; m.gapMs[0] = 80;
            m.freqHz[1] = 660; m.durationMs[1] = 120; m.gapMs[1] = 0;
            break;
        default:
            m.steps = 0;
    }
    return m;
}

inline unsigned long cooldownFor(NotifyEvent event) {
    switch (event) {
        case NotifyEvent::AlertEnv: return 600000;   // 10 min
        case NotifyEvent::AlertSensor: return 300000;
        case NotifyEvent::ConnectivityLost: return 300000;
        case NotifyEvent::ConnectivityRecovered: return 300000;
        case NotifyEvent::BootOk: return 0;          // once per boot anyway
        default: return 300000;
    }
}

// Priority: higher number wins when several transitions happen in the same cycle.
inline int priorityOf(NotifyEvent event) {
    switch (event) {
        case NotifyEvent::AlertEnv: return 3;
        case NotifyEvent::AlertSensor: return 2;
        case NotifyEvent::ConnectivityLost: return 2;
        case NotifyEvent::ConnectivityRecovered: return 1;
        case NotifyEvent::BootOk: return 1;
        default: return 0;
    }
}

inline bool isLowPriority(NotifyEvent event) {
    return priorityOf(event) <= 1;
}

// Quiet window in minutes-of-day UTC. Default 01:00-10:00 UTC == 22:00-07:00 Brazil.
struct QuietWindow {
    int startMinUtc = 60;    // 01:00 UTC
    int endMinUtc = 600;     // 10:00 UTC
};

inline bool isQuietTime(const QuietWindow& w, int minutesOfDayUtc) {
    if (minutesOfDayUtc < 0) return false;  // unknown time is not quiet time
    if (w.startMinUtc <= w.endMinUtc) {
        return minutesOfDayUtc >= w.startMinUtc && minutesOfDayUtc < w.endMinUtc;
    }
    return minutesOfDayUtc >= w.startMinUtc || minutesOfDayUtc < w.endMinUtc;
}

struct NotifySnapshot {
    bool bootCompleted = false;
    bool alertEnvActive = false;
    bool sensorFault = false;
    bool connectivityFaultProlonged = false;
};

inline NotifySnapshot snapshotFromStatus(const NodeStatus& s, bool alertEnvActive) {
    NotifySnapshot snap;
    snap.bootCompleted = !s.booting;
    snap.alertEnvActive = alertEnvActive;
    snap.sensorFault = s.sensorFault;
    snap.connectivityFaultProlonged = s.connectivityFaultProlonged;
    return snap;
}

struct NotifyDetector {
    NotifySnapshot prev;
    bool hasPrev = false;
    unsigned long lastFiredAtMs[6] = {0, 0, 0, 0, 0, 0};

    // Returns the highest-priority fresh transition event, or None.
    // Cooldown suppresses re-firing; the FIRST occurrence always fires.
    NotifyEvent detect(const NotifySnapshot& curr, unsigned long nowMs) {
        if (!hasPrev) {
            prev = curr;
            hasPrev = true;
            return NotifyEvent::None;
        }
        NotifyEvent best = NotifyEvent::None;

        auto consider = [&](NotifyEvent event, bool edge) {
            if (!edge) return;
            if (priorityOf(event) <= priorityOf(best)) return;
            const unsigned long last = lastFiredAtMs[static_cast<int>(event)];
            const unsigned long cooldown = cooldownFor(event);
            if (last != 0 && cooldown > 0 && (nowMs - last) < cooldown) return;
            best = event;
        };

        if (curr.bootCompleted) {
            consider(NotifyEvent::BootOk, !prev.bootCompleted);
            consider(NotifyEvent::AlertEnv, curr.alertEnvActive && !prev.alertEnvActive);
            consider(NotifyEvent::AlertSensor, curr.sensorFault && !prev.sensorFault);
            consider(NotifyEvent::ConnectivityLost, curr.connectivityFaultProlonged && !prev.connectivityFaultProlonged);
            consider(NotifyEvent::ConnectivityRecovered, !curr.connectivityFaultProlonged && prev.connectivityFaultProlonged);
        }

        prev = curr;
        if (best != NotifyEvent::None) {
            lastFiredAtMs[static_cast<int>(best)] = nowMs;
        }
        return best;
    }
};

// Quiet-hours policy per SDD section 5:
// - inside quiet window: nothing plays
// - unknown time (NTP unsynced): low-priority sounds are suppressed, others play
inline bool quietPolicyAllows(NotifyEvent event, bool quietNow, bool timeKnown) {
    if (quietNow) return false;
    if (!timeKnown && isLowPriority(event)) return false;
    return true;
}
