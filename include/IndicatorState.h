#pragma once

#include "LedPattern.h"
#include "NodeStatus.h"

// Central arbitration of the two indicator LEDs — pure logic, native-testable.
//
// Priority rules (highest first), derived from the mission table:
//
// GREEN LED
//   1. critical fault                      -> Off
//   2. booting                             -> SlowBlink
//   3. wifi connected, MQTT unavailable    -> IntermittentBlink
//      (also applies when wifi itself is down after boot: connectivity language)
//   4. audio playing                       -> SoftPulse
//   5. wifi + MQTT connected               -> On
//
// RED LED
//   1. critical fault                      -> On
//   2. prolonged connectivity fault        -> IntermittentBlink
//   3. sensor fault                        -> SlowBlink
//   4. otherwise                           -> Off
//
// The struct intentionally carries only real, measurable inputs. No privacy,
// microphone or physical-switch state exists yet; those future sources will be
// added here when the hardware is installed (see mission section 4).

struct IndicatorInputs {
    bool booting = false;
    bool wifiConnected = false;
    bool mqttConnected = false;
    bool audioPlaying = false;
    bool sensorFault = false;
    bool connectivityFaultProlonged = false;
    bool criticalFault = false;
};

struct IndicatorModes {
    LedPatternMode green = LedPatternMode::Off;
    LedPatternMode red = LedPatternMode::Off;
};

inline IndicatorModes resolveIndicatorModes(const IndicatorInputs& in) {
    IndicatorModes modes;

    if (in.criticalFault) {
        modes.green = LedPatternMode::Off;
    } else if (in.booting) {
        modes.green = LedPatternMode::SlowBlink;
    } else if (!in.mqttConnected) {
        modes.green = LedPatternMode::IntermittentBlink;
    } else if (in.audioPlaying) {
        modes.green = LedPatternMode::SoftPulse;
    } else {
        modes.green = LedPatternMode::On;
    }

    if (in.criticalFault) {
        modes.red = LedPatternMode::On;
    } else if (in.connectivityFaultProlonged) {
        modes.red = LedPatternMode::IntermittentBlink;
    } else if (in.sensorFault) {
        modes.red = LedPatternMode::SlowBlink;
    } else {
        modes.red = LedPatternMode::Off;
    }

    return modes;
}

// Convenience adapter: the main loop owns a NodeStatus snapshot; the indicator
// arbitration only needs the fault/connectivity subset.
inline IndicatorInputs inputsFromNodeStatus(const NodeStatus& status) {
    IndicatorInputs inputs;
    inputs.booting = status.booting;
    inputs.wifiConnected = status.wifiConnected;
    inputs.mqttConnected = status.mqttConnected;
    inputs.audioPlaying = status.audioPlaying;
    inputs.sensorFault = status.sensorFault;
    inputs.connectivityFaultProlonged = status.connectivityFaultProlonged;
    inputs.criticalFault = status.criticalFault;
    return inputs;
}
