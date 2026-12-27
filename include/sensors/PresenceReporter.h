#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <string>

#include "IMqttClient.h"
#include "connectivity/ConnectivityEnvelope.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"
#include "sensors/PresenceTracker.h"

// PresenceV1 (spec-lite-radar-presence.md §3): topico aditivo
// home/{room}/{device}/presence, envelope v2.0. Publica na transicao de
// `occupied` (imediata) e como resumo a cada 60 s, mesma cadencia do
// SensorHealthReporter: o consumidor sempre tem um dado fresco sem flood.
// QoS 0, sem retain (retain velho e mentira velha — decisao adiada na spec).
namespace sensors {

constexpr uint32_t kPresenceSummaryPeriodMs = 60000;

class PresenceReporter {
public:
    PresenceReporter(const DeviceIdentity& device, const FirmwareIdentity& firmware, BootIdentity& boot)
        : device_(device), firmware_(firmware), boot_(boot) {}

    bool loop(uint32_t nowMs, IMqttClient& client, const PresenceTracker& tracker, bool timeSynchronized) {
        if (!client.connected()) return false;
        const bool changed = !everPublished_ || tracker.occupied() != lastOccupied_;
        const bool summaryDue = everPublished_ && nowMs - lastPublishMs_ >= kPresenceSummaryPeriodMs;
        if (!changed && !summaryDue) return false;

        JsonDocument doc;
        connectivity::writeEnvelope(doc, device_, firmware_, boot_, nowMs, true, timeSynchronized);
        doc["occupied"] = tracker.occupied();
        doc["motionActive"] = tracker.motionActive();
        doc["sensorValid"] = tracker.sensorValid();
        doc["motionEventCount"] = tracker.motionEventCount();
        doc["clearAfterMs"] = tracker.clearAfterMs();
        if (tracker.hasSeenMotion()) {
            doc["lastMotionUptimeMs"] = tracker.lastMotionUptimeMs();
        }

        std::string payload;
        serializeJson(doc, payload);
        const std::string topic = connectivity::topicPrefixFor(device_) + "presence";
        if (!client.publish(topic.c_str(), payload.c_str())) return false;

        lastOccupied_ = tracker.occupied();
        lastPublishMs_ = nowMs;
        everPublished_ = true;
        return true;
    }

private:
    const DeviceIdentity& device_;
    const FirmwareIdentity& firmware_;
    BootIdentity& boot_;
    bool lastOccupied_ = false;
    uint32_t lastPublishMs_ = 0;
    bool everPublished_ = false;
};

}  // namespace sensors
