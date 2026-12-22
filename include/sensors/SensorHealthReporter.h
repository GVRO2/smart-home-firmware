#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <cstring>
#include <string>

#include "IMqttClient.h"
#include "connectivity/ConnectivityEnvelope.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"
#include "sensors/SensorHealthMonitor.h"

// SensorHealthV1 publisher (nelson-device-core T8, contract). Publishes on
// state change immediately and otherwise as a summary at most every 60 s —
// the exact cadence the contract assigns to diagnostics/sensors. Fields per
// contract §6: sensorId, state, consecutiveErrors, restartCount (passthrough
// from the adapter, which owns recovery mechanics), plus optional
// lastValidUptimeMs (omitted when the sensor never produced a valid reading —
// never an invented zero timestamp) and lastErrorCode when present.
namespace sensors {

constexpr uint32_t kSensorHealthSummaryPeriodMs = 60000;

class SensorHealthReporter {
public:
    SensorHealthReporter(const DeviceIdentity& device, const FirmwareIdentity& firmware,
                         BootIdentity& boot, const char* sensorId)
        : device_(device), firmware_(firmware), boot_(boot), sensorId_(sensorId) {}

    bool loop(uint32_t nowMs, IMqttClient& client, const SensorHealthMonitor& monitor,
              uint32_t adapterRestartCount) {
        if (!client.connected()) return false;
        const bool changed = !everPublished_ ||
                             std::strcmp(monitor.stateName(), lastPublishedState_) != 0;
        const bool summaryDue = everPublished_ &&
                                nowMs - lastPublishMs_ >= kSensorHealthSummaryPeriodMs;
        if (!changed && !summaryDue) return false;

        JsonDocument doc;
        connectivity::writeEnvelope(doc, device_, firmware_, boot_, nowMs, true);
        doc["sensorId"] = sensorId_;
        doc["state"] = monitor.stateName();
        doc["consecutiveErrors"] = monitor.consecutiveErrors();
        doc["restartCount"] = adapterRestartCount;
        if (monitor.lastValidUptimeMs() > 0) {
            doc["lastValidUptimeMs"] = monitor.lastValidUptimeMs();
        }
        if (monitor.lastErrorCode() != nullptr) {
            doc["lastErrorCode"] = monitor.lastErrorCode();
        }

        std::string payload;
        serializeJson(doc, payload);
        std::string topic = connectivity::topicPrefixFor(device_) + "diagnostics/sensors";
        if (!client.publish(topic.c_str(), payload.c_str())) return false;

        std::strncpy(lastPublishedState_, monitor.stateName(), sizeof(lastPublishedState_) - 1);
        lastPublishedState_[sizeof(lastPublishedState_) - 1] = '\0';
        lastPublishMs_ = nowMs;
        everPublished_ = true;
        return true;
    }

private:
    const DeviceIdentity& device_;
    const FirmwareIdentity& firmware_;
    BootIdentity& boot_;
    const char* sensorId_;
    char lastPublishedState_[16] = "";
    uint32_t lastPublishMs_ = 0;
    bool everPublished_ = false;
};

}  // namespace sensors
