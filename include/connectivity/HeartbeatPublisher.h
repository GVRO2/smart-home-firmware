#pragma once

#include <cstdint>
#include <string>

#include "IMqttClient.h"
#include "connectivity/ConnectivityEnvelope.h"
#include "connectivity/DeviceHealthResolver.h"

// Heartbeat publisher (nelson-device-core T9, contract HeartbeatV1).
// Emits at most one heartbeat per 15 s while MQTT is connected — the first
// loop() call after construction publishes immediately so consumers see a
// fresh heartbeat soon after boot/connect. Carries health and operation as
// independent fields plus uptimeMs; never an availability field (that is a
// transport fact published on the availability topic). Payload stays well
// inside the contract's 256 B limit. timeSynchronized is reported as false:
// v1 heartbeats make no wall-clock claims (uptimeMs is monotonic).
namespace connectivity {

constexpr uint32_t kHeartbeatPeriodMs = 15000;

class HeartbeatPublisher {
public:
    HeartbeatPublisher(const DeviceIdentity& device, const FirmwareIdentity& firmware,
                       BootIdentity& boot, uint32_t (*uptimeMsSupplier)())
        : device_(device), firmware_(firmware), boot_(boot), uptimeMsSupplier_(uptimeMsSupplier) {}

    bool loop(uint32_t nowMs, IMqttClient& client, const HealthInputs& inputs) {
        if (!client.connected()) return false;
        if (everPublished_ && nowMs - lastPublishMs_ < kHeartbeatPeriodMs) return false;

        JsonDocument doc;
        writeEnvelope(doc, device_, firmware_, boot_,
                      uptimeMsSupplier_ != nullptr ? uptimeMsSupplier_() : 0, true);
        doc["health"] = resolveHealth(inputs);
        doc["operation"] = resolveOperation(inputs);

        std::string payload;
        serializeJson(doc, payload);
        std::string topic = topicPrefixFor(device_) + "status/heartbeat";
        if (!client.publish(topic.c_str(), payload.c_str())) return false;

        everPublished_ = true;
        lastPublishMs_ = nowMs;
        return true;
    }

private:
    const DeviceIdentity& device_;
    const FirmwareIdentity& firmware_;
    BootIdentity& boot_;
    uint32_t (*uptimeMsSupplier_)();
    uint32_t lastPublishMs_ = 0;
    bool everPublished_ = false;
};

}  // namespace connectivity
