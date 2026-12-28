#pragma once

// Display screen rotation state machine — pure logic, native-testable.
//
// Screen precedence (highest first):
//   1. Boot         — while the node is still initialising.
//   2. Alert        — any active alert condition overrides normal rotation.
//   3. Offline      — wifi down (post-boot) shows the offline screen.
//   4. House mood   — a house event from Home Assistant holds the Face screen.
//   5. Rotation     — Face -> Environment -> Diagnostics -> Face ...
//
// Future Nelson-driven states (NELSON_IDLE/LISTENING/THINKING/SPEAKING/...)
// will plug in as additional inputs here once a real integration exists.

enum class DisplayScreen {
    Boot,
    Face,
    Environment,
    Diagnostics,
    Alert,
    Offline
};

struct DisplayTimingConfig {
    unsigned long faceMs = 15000;
    unsigned long environmentMs = 10000;
    unsigned long diagnosticsMs = 5000;
    unsigned long alertMs = 6000;
    unsigned long offlineMs = 5000;
};

struct DisplayInputs {
    bool booting = false;
    bool wifiConnected = false;
    bool hasAlert = false;
    bool houseMoodActive = false;
};

struct DisplayRotation {
    DisplayScreen rotationScreen = DisplayScreen::Face;
    unsigned long rotationEnteredAtMs = 0;
    unsigned long overrideEnteredAtMs = 0;
    bool wasOverridden = false;

    unsigned long dwellFor(DisplayScreen screen, const DisplayTimingConfig& cfg) const {
        switch (screen) {
            case DisplayScreen::Face: return cfg.faceMs;
            case DisplayScreen::Environment: return cfg.environmentMs;
            case DisplayScreen::Diagnostics: return cfg.diagnosticsMs;
            case DisplayScreen::Alert: return cfg.alertMs;
            case DisplayScreen::Offline: return cfg.offlineMs;
            case DisplayScreen::Boot: return 0;
        }
        return cfg.faceMs;
    }

    static DisplayScreen nextRotationScreen(DisplayScreen current) {
        switch (current) {
            case DisplayScreen::Face: return DisplayScreen::Environment;
            case DisplayScreen::Environment: return DisplayScreen::Diagnostics;
            case DisplayScreen::Diagnostics:
            default: return DisplayScreen::Face;
        }
    }
};

// Advances the state machine. Mutable rotation state lives in `rot` so the
// logic itself stays free of hidden globals.
inline DisplayScreen resolveDisplayScreen(
    const DisplayInputs& in,
    const DisplayTimingConfig& cfg,
    DisplayRotation& rot,
    unsigned long nowMs
) {
    if (in.booting) {
        rot.wasOverridden = false;
        return DisplayScreen::Boot;
    }

    const bool overridden = in.hasAlert || !in.wifiConnected;
    if (overridden) {
        if (!rot.wasOverridden) {
            rot.overrideEnteredAtMs = nowMs;
            rot.wasOverridden = true;
        }
        // Alert wins over Offline: the alert screen itself lists connectivity faults.
        return in.hasAlert ? DisplayScreen::Alert : DisplayScreen::Offline;
    }

    if (rot.wasOverridden) {
        // Resuming normal rotation: restart the rotation dwell so screens don't flip instantly.
        rot.rotationEnteredAtMs = nowMs;
        rot.wasOverridden = false;
    }

    if (in.houseMoodActive) {
        // Hold the face (where the mood and its label live) without touching the
        // rotation, which resumes from Face once the mood expires.
        rot.rotationScreen = DisplayScreen::Face;
        rot.rotationEnteredAtMs = nowMs;
        return DisplayScreen::Face;
    }

    const unsigned long dwell = rot.dwellFor(rot.rotationScreen, cfg);
    if (nowMs - rot.rotationEnteredAtMs >= dwell) {
        rot.rotationScreen = DisplayRotation::nextRotationScreen(rot.rotationScreen);
        rot.rotationEnteredAtMs = nowMs;
    }
    return rot.rotationScreen;
}
