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
// inside the contract's 256 B limit.
//
// Retry suppression: when publish() reports failure, the next attempt is
// held back by kHeartbeatRetrySuppressMs instead of firing on the very next
// loop iteration. Rationale: publish() can report failure while partial or
// even complete bytes still reached the broker during connection
// stabilization — the immediate retry then produces a duplicate heartbeat
// (observed in the T9 physical rehearsal as two heartbeats 1.2 s apart right
// after connect). A heartbeat is a cadence signal, not an alarm: delaying
// the retry a few seconds costs nothing and eliminates the duplicate under
// every candidate mechanism. timeSynchronized mirrors the NTP state the
// caller wires in via setTimeSynchronized — consumers can then know whether
// wall-clock claims elsewhere in the system are trustworthy.
namespace connectivity {

constexpr uint32_t kHeartbeatPeriodMs = 15000;
constexpr uint32_t kHeartbeatRetrySuppressMs = 5000;

class HeartbeatPublisher {
public:
    HeartbeatPublisher(const DeviceIdentity& device, const FirmwareIdentity& firmware,
                       BootIdentity& boot, uint32_t (*uptimeMsSupplier)())
        : device_(device), firmware_(firmware), boot_(boot), uptimeMsSupplier_(uptimeMsSupplier) {}

    void setTimeSynchronized(bool synchronized) {
        timeSynchronized_ = synchronized;
    }

    bool loop(uint32_t nowMs, IMqttClient& client, const HealthInputs& inputs) {
        if (!client.connected()) return false;
        if (everPublished_ && nowMs - lastPublishMs_ < kHeartbeatPeriodMs) return false;
        if (attempted_ && !lastAttemptSucceeded_ && nowMs - lastAttemptMs_ < kHeartbeatRetrySuppressMs) {
            return false;
        }

        JsonDocument doc;
        writeEnvelope(doc, device_, firmware_, boot_,
                      uptimeMsSupplier_ != nullptr ? uptimeMsSupplier_() : 0, true,
                      timeSynchronized_);
        doc["health"] = resolveHealth(inputs);
        doc["operation"] = resolveOperation(inputs);

        std::string payload;
        serializeJson(doc, payload);
        std::string topic = topicPrefixFor(device_) + "status/heartbeat";
        attempted_ = true;
        lastAttemptMs_ = nowMs;
        if (!client.publish(topic.c_str(), payload.c_str())) {
            lastAttemptSucceeded_ = false;
            return false;
        }

        lastAttemptSucceeded_ = true;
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
    uint32_t lastAttemptMs_ = 0;
    bool attempted_ = false;
    bool lastAttemptSucceeded_ = false;
    bool timeSynchronized_ = false;
};

}  // namespace connectivity
