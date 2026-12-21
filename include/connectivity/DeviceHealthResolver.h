#pragma once

// Device health/operation resolution (nelson-device-core T9, ADR-0006).
// availability, health and operation are INDEPENDENT fields — never a single
// merged enum. This resolver covers only health and operation; availability
// is a transport-level fact handled by AvailabilityPublisher.
//
// v1 rules, deliberately conservative and honest:
//  - DEGRADED when any local fault signal is present (sensor fault) or the
//    device knows its MQTT link is down while Wi-Fi is up — the device is
//    healthy but its reporting path is impaired.
//  - HEALTHY otherwise. FAILED is reserved for future critical-fault signals
//    (e.g. sensor restart exhaustion in T8) — v1 has no input that justifies
//    it, and inventing one would be a false claim.
//  - operation is RUNNING in v1; UPDATING/RECOVERING are reserved for the
//    OTA track (ADRs 0009–0011, still Proposed — no OTA work here).
namespace connectivity {

struct HealthInputs {
    bool wifiConnected = true;
    bool mqttConnected = true;
    bool sensorFault = false;
};

inline const char* resolveHealth(const HealthInputs& inputs) {
    if (inputs.sensorFault) return "DEGRADED";
    if (inputs.wifiConnected && !inputs.mqttConnected) return "DEGRADED";
    return "HEALTHY";
}

inline const char* resolveOperation(const HealthInputs&) {
    return "RUNNING";
}

}  // namespace connectivity
