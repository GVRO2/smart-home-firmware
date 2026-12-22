#pragma once

#include <string>

#include "diagnostics/DiagnosticEvent.h"
#include "diagnostics/LogLevel.h"

// Connectivity and sensor-transition diagnostic event helpers
// (nelson-device-core — expanded remote diagnostics). Pure logic, no I/O:
// the tracker detects state transitions across loop iterations and produces
// structured events; main.cpp feeds them into DiagnosticLogger. First
// observation is always silent — boot state is already narrated by
// boot_completed and the availability/heartbeat channels, so an initial
// "connected" event would be pure noise. MQTT disconnect events carry the
// client state errno in the message because that integer is the single most
// useful fact when debugging a drop remotely (PubSubClient state codes).
namespace diagnostics {

class ConnectivityEventTracker {
public:
    bool trackWifi(bool connected, DiagnosticEvent& event) {
        if (!wifiInitialized_) {
            wifiInitialized_ = true;
            wifiWasConnected_ = connected;
            return false;
        }
        if (connected == wifiWasConnected_) return false;
        wifiWasConnected_ = connected;
        event.component = "connectivity";
        event.level = connected ? DiagnosticLevel::Info : DiagnosticLevel::Warn;
        event.code = connected ? "wifi_connected" : "wifi_disconnected";
        event.message = connected ? "wifi association regained" : "wifi association lost";
        event.repeatCount = 1;
        return true;
    }

    bool trackMqtt(bool connected, int mqttState, DiagnosticEvent& event) {
        if (!mqttInitialized_) {
            mqttInitialized_ = true;
            mqttWasConnected_ = connected;
            return false;
        }
        if (connected == mqttWasConnected_) return false;
        mqttWasConnected_ = connected;
        event.component = "connectivity";
        event.level = connected ? DiagnosticLevel::Info : DiagnosticLevel::Warn;
        event.code = connected ? "mqtt_connected" : "mqtt_disconnected";
        event.message = connected
            ? "mqtt broker connection established"
            : "mqtt broker connection lost state=" + std::to_string(mqttState);
        event.repeatCount = 1;
        return true;
    }

private:
    bool wifiInitialized_ = false;
    bool wifiWasConnected_ = false;
    bool mqttInitialized_ = false;
    bool mqttWasConnected_ = false;
};

// Severity policy: entering FAILED is Error (operator attention), entering
// DEGRADED or RECOVERING is Warn (something is wrong but the subsystem copes),
// everything else — notably recovery back to HEALTHY — is Info.
inline DiagnosticLevel sensorTransitionLevel(const char* toState) {
    const std::string target(toState);
    if (target == "FAILED") return DiagnosticLevel::Error;
    if (target == "DEGRADED" || target == "RECOVERING") return DiagnosticLevel::Warn;
    return DiagnosticLevel::Info;
}

inline DiagnosticEvent buildSensorTransitionEvent(const char* sensorId, const char* fromState,
                                                  const char* toState) {
    DiagnosticEvent event;
    event.component = std::string("sensor/") + sensorId;
    event.level = sensorTransitionLevel(toState);
    event.code = "state_transition";
    event.message = std::string(fromState) + " -> " + toState;
    event.repeatCount = 1;
    return event;
}

}  // namespace diagnostics
