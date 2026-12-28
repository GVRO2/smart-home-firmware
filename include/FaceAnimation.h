#pragma once

#include "display/HouseMood.h"

// Nelson face animation — pure logic, native-testable.
//
// Expressions map only to real, measurable node conditions:
//   Available      — wifi + MQTT up, nothing playing, no fault.
//   PlayingAudio   — audio playback in progress.
//   Attention      — radar detected motion recently (real sensor data).
//   Fault          — sensor or connectivity fault active.
//   Disconnected   — wifi or MQTT down (post-boot).
//   Resting        — reserved for future sleep/privacy states; not selected
//                    automatically yet because no real source exists.
//   HouseHappy / HouseConcerned / HouseAlert
//                  — a real house event sent by Home Assistant
//                    (DisplayCommandV1); expires on its own.
//
// No listening/thinking expressions exist: there is no real integration
// informing those states (mission constraint).

enum class FaceExpression {
    Available,
    PlayingAudio,
    Attention,
    Fault,
    Disconnected,
    Resting,
    HouseHappy,
    HouseConcerned,
    HouseAlert
};

struct FaceExpressionInputs {
    bool wifiConnected = false;
    bool mqttConnected = false;
    bool audioPlaying = false;
    bool motionRecentlyDetected = false;
    bool extendedInactivity = false;
    bool faultActive = false;
    HouseMood houseMood = HouseMood::None;
};

inline FaceExpression resolveFaceExpression(const FaceExpressionInputs& in) {
    if (!in.wifiConnected || !in.mqttConnected) {
        return FaceExpression::Disconnected;
    }
    if (in.faultActive) {
        return FaceExpression::Fault;
    }
    // A house alert outranks speech: the face keeps the alert while the warning
    // is spoken. Calmer house moods yield to the speaking mouth.
    if (in.houseMood == HouseMood::Alert) {
        return FaceExpression::HouseAlert;
    }
    if (in.audioPlaying) {
        return FaceExpression::PlayingAudio;
    }
    if (in.houseMood == HouseMood::Concerned) {
        return FaceExpression::HouseConcerned;
    }
    if (in.houseMood == HouseMood::Happy) {
        return FaceExpression::HouseHappy;
    }
    if (in.motionRecentlyDetected) {
        return FaceExpression::Attention;
    }
    if (in.extendedInactivity) {
        return FaceExpression::Resting;
    }
    return FaceExpression::Available;
}

struct FaceFrame {
    bool eyesOpen = true;
    int eyeOffsetX = 0;   // -2..2 px horizontal wander
    int eyeOffsetY = 0;   // -1..1 px vertical wander
    int eyeRadius = 4;    // px; Attention widens the eyes slightly
    int mouthOpen = 0;    // 0..4 px vertical opening (speech animation)
    bool mouthSmile = true;
    bool sleepyLids = false;
};

constexpr unsigned long FACE_BLINK_PERIOD_MS = 3800;
constexpr unsigned long FACE_BLINK_CLOSE_MS = 140;
constexpr unsigned long FACE_EYE_WANDER_PERIOD_MS = 7000;
constexpr unsigned long FACE_SPEECH_PERIOD_MS = 300;

// Deterministic pseudo-random blink jitter so blinking does not look robotic:
// the blink window shifts slightly cycle over cycle.
inline unsigned long faceBlinkJitterMs(unsigned long nowMs) {
    const unsigned long cycle = nowMs / FACE_BLINK_PERIOD_MS;
    return (cycle * 2654435761u) % 900;  // knuth hash, jitter 0..899 ms
}

inline bool faceEyesOpenAt(unsigned long nowMs) {
    const unsigned long jitter = faceBlinkJitterMs(nowMs);
    const unsigned long t = (nowMs + jitter) % FACE_BLINK_PERIOD_MS;
    return t >= FACE_BLINK_CLOSE_MS;
}

// Triangular wave in [-amplitude, amplitude] with the given period — cheap eye wander.
inline int triangularWave(unsigned long nowMs, unsigned long periodMs, int amplitude) {
    const unsigned long half = periodMs / 2;
    const unsigned long t = nowMs % periodMs;
    const long phase = (t < half) ? static_cast<long>(t) : static_cast<long>(periodMs - t);
    return static_cast<int>((phase * 2 * amplitude) / half) - amplitude;
}

inline FaceFrame computeFaceFrame(FaceExpression expression, unsigned long nowMs) {
    FaceFrame frame;

    switch (expression) {
        case FaceExpression::Available:
            frame.eyesOpen = faceEyesOpenAt(nowMs);
            frame.eyeOffsetX = triangularWave(nowMs, FACE_EYE_WANDER_PERIOD_MS, 2);
            frame.eyeRadius = 4;
            frame.mouthSmile = true;
            break;
        case FaceExpression::PlayingAudio:
            frame.eyesOpen = faceEyesOpenAt(nowMs);
            frame.eyeOffsetX = triangularWave(nowMs, FACE_EYE_WANDER_PERIOD_MS, 1);
            frame.eyeRadius = 4;
            frame.mouthSmile = true;
            // Speech-like mouth animation while audio plays.
            frame.mouthOpen = 1 + ((nowMs / FACE_SPEECH_PERIOD_MS) % 3);
            break;
        case FaceExpression::Attention:
            frame.eyesOpen = true;  // no blinking while attentive
            frame.eyeOffsetX = triangularWave(nowMs, FACE_EYE_WANDER_PERIOD_MS / 2, 2);
            frame.eyeRadius = 5;
            frame.mouthSmile = false;
            break;
        case FaceExpression::Fault:
            frame.eyesOpen = faceEyesOpenAt(nowMs);
            frame.eyeRadius = 3;
            frame.mouthSmile = false;
            break;
        case FaceExpression::Disconnected:
            frame.eyesOpen = faceEyesOpenAt(nowMs * 2);  // slower, sleepy blinking
            frame.eyeRadius = 3;
            frame.mouthSmile = false;
            frame.sleepyLids = true;
            break;
        case FaceExpression::Resting:
            frame.eyesOpen = false;
            frame.eyeRadius = 3;
            frame.mouthSmile = true;
            frame.sleepyLids = true;
            break;
        case FaceExpression::HouseHappy:
            frame.eyesOpen = faceEyesOpenAt(nowMs);
            frame.eyeOffsetY = -1;  // looking up, cheerful
            frame.eyeRadius = 4;
            frame.mouthSmile = true;
            frame.mouthOpen = 0;
            break;
        case FaceExpression::HouseConcerned:
            frame.eyesOpen = faceEyesOpenAt(nowMs);
            frame.eyeOffsetY = 1;   // looking down
            frame.eyeRadius = 4;
            frame.mouthSmile = false;
            break;
        case FaceExpression::HouseAlert:
            frame.eyesOpen = true;  // no blinking during an alert
            frame.eyeOffsetX = triangularWave(nowMs, 1200, 2);  // quick scan left/right
            frame.eyeRadius = 5;
            frame.mouthSmile = false;
            break;
    }

    return frame;
}
