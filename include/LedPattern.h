#pragma once

// Pure LED pattern logic — no Arduino dependencies, fully testable in native env.
//
// Pattern semantics (provisional mission mapping):
// - Off:               LED always off.
// - On:                LED always on.
// - SlowBlink:         1000 ms period, 50% duty ("piscada lenta").
// - IntermittentBlink: 250 ms period, 50% duty ("piscada intermitente").
// - SoftPulse:         mostly on with short off dips ("piscada suave", used during audio playback).

enum class LedPatternMode {
    Off,
    On,
    SlowBlink,
    IntermittentBlink,
    SoftPulse
};

constexpr unsigned long LED_SLOW_BLINK_PERIOD_MS = 1000;
constexpr unsigned long LED_INTERMITTENT_BLINK_PERIOD_MS = 250;
constexpr unsigned long LED_SOFT_PULSE_PERIOD_MS = 1000;
constexpr unsigned long LED_SOFT_PULSE_OFF_MS = 150;

// Stateless: computes whether the LED should be lit at the given instant.
// phaseOffsetMs allows decoupling patterns between LEDs sharing a mode.
inline bool ledPatternIsOn(LedPatternMode mode, unsigned long nowMs, unsigned long phaseOffsetMs = 0) {
    const unsigned long t = nowMs + phaseOffsetMs;
    switch (mode) {
        case LedPatternMode::Off:
            return false;
        case LedPatternMode::On:
            return true;
        case LedPatternMode::SlowBlink:
            return (t % LED_SLOW_BLINK_PERIOD_MS) < (LED_SLOW_BLINK_PERIOD_MS / 2);
        case LedPatternMode::IntermittentBlink:
            return (t % LED_INTERMITTENT_BLINK_PERIOD_MS) < (LED_INTERMITTENT_BLINK_PERIOD_MS / 2);
        case LedPatternMode::SoftPulse:
            return (t % LED_SOFT_PULSE_PERIOD_MS) >= LED_SOFT_PULSE_OFF_MS;
    }
    return false;
}
