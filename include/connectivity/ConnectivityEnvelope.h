#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <string>

#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"

// Shared v2.0 envelope serialization for connectivity payloads (heartbeat,
// availability). Mirrors the envelope rules of DiagnosticLogger — sequence
// comes from the SAME BootIdentity instance, so ordering is monotonic across
// every event type the device emits in a boot. Deliberately not refactored
// into DiagnosticLogger's internals: the logger's truncation machinery is
// unnecessary here because these payloads are small and fixed-shape.
namespace connectivity {

inline void writeEnvelope(JsonDocument& doc, const DeviceIdentity& device,
                          const FirmwareIdentity& firmware, BootIdentity& boot,
                          uint32_t uptimeMs, bool includeUptime,
                          bool timeSynchronized = false) {
    doc["schemaVersion"] = "2.0";
    doc["deviceId"] = device.deviceId();
    doc["room"] = device.room();
    doc["bootId"] = boot.bootId();
    doc["sequence"] = boot.nextSequence();
    if (includeUptime) {
        doc["uptimeMs"] = uptimeMs;
    }
    doc["firmwareVersion"] = firmware.firmwareVersion();
    if (firmware.hasCommitId()) {
        doc["commitId"] = firmware.commitId();
    }
    doc["timeSynchronized"] = timeSynchronized;
    doc["replay"] = false;
}

inline std::string topicPrefixFor(const DeviceIdentity& device) {
    return "home/" + device.room() + "/" + device.deviceId() + "/";
}

}  // namespace connectivity
