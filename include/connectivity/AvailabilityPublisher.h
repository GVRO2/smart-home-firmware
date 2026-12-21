#pragma once

#include <cstdint>
#include <string>

#include "IMqttClient.h"
#include "connectivity/ConnectivityEnvelope.h"

// Availability payloads and publisher (nelson-device-core T9, contract
// AvailabilityV1). Availability is a transport-level fact, independent from
// health/operation — these payloads never carry health fields.
//
// ONLINE is published retained by the device on every successful (re)connect,
// with uptimeMs and cause. The LWT payload is pre-configured at connect time
// with OFFLINE and cause "lwt": per contract §6 it carries NO uptimeMs and no
// occurredAt — a pre-configured will has no trustworthy timestamp, and
// consumers must not infer health from it. It does carry a real, unique
// (bootId, sequence) pair consumed at connect time: the will fires at most
// once per connection, so the sequence can never collide with a live event,
// and consumer dedupe keeps working. The small sequence gap this creates is
// harmless — the contract never requires contiguity.
namespace connectivity {

inline std::string buildAvailabilityPayload(const DeviceIdentity& device,
                                            const FirmwareIdentity& firmware, BootIdentity& boot,
                                            uint32_t (*uptimeMsSupplier)(),
                                            const char* availability, const char* cause) {
    JsonDocument doc;
    writeEnvelope(doc, device, firmware, boot,
                  uptimeMsSupplier != nullptr ? uptimeMsSupplier() : 0, true);
    doc["availability"] = availability;
    doc["cause"] = cause;
    std::string payload;
    serializeJson(doc, payload);
    return payload;
}

inline std::string buildLwtPayload(const DeviceIdentity& device,
                                   const FirmwareIdentity& firmware, BootIdentity& boot) {
    JsonDocument doc;
    writeEnvelope(doc, device, firmware, boot, 0, false);  // no uptimeMs: see header note
    doc["availability"] = "OFFLINE";
    doc["cause"] = "lwt";
    std::string payload;
    serializeJson(doc, payload);
    return payload;
}

inline bool publishOnlineAvailability(IMqttClient& client, const DeviceIdentity& device,
                                      const FirmwareIdentity& firmware, BootIdentity& boot,
                                      uint32_t (*uptimeMsSupplier)()) {
    if (!client.connected()) return false;
    std::string payload = buildAvailabilityPayload(device, firmware, boot, uptimeMsSupplier,
                                                   "ONLINE", "connect");
    std::string topic = topicPrefixFor(device) + "status/availability";
    return client.publishRetained(topic.c_str(), payload.c_str());
}

}  // namespace connectivity
