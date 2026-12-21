#pragma once

#include <cstdint>

// Reconnect backoff with jitter (nelson-device-core T9, hard rule R-03/R-07).
// Exponential from a 1 s base, doubling per consecutive failure, capped at
// 30 s, with deterministic jitter of up to ±20 %. Jitter is derived from a
// stable hash of (deviceId, failureCount): it decorrelates fleet devices
// without needing a random source — which keeps native tests deterministic
// and avoids draining entropy on the device for a non-security purpose.
namespace connectivity {

constexpr uint32_t kBackoffBaseMs = 1000;
constexpr uint32_t kBackoffCapMs = 30000;

inline uint32_t backoffBaseMs(uint32_t consecutiveFailures, uint32_t) {
    uint32_t shift = consecutiveFailures > 5 ? 5 : consecutiveFailures;
    uint32_t delay = kBackoffBaseMs << shift;
    return delay > kBackoffCapMs ? kBackoffCapMs : delay;
}

inline uint32_t jitterSeedFor(const char* deviceId, uint32_t consecutiveFailures) {
    // FNV-1a over the device id, mixed with the failure count. Deterministic
    // per (device, failure) pair; distinct across the fleet.
    uint32_t hash = 2166136261u;
    for (const char* p = deviceId; p != nullptr && *p != '\0'; ++p) {
        hash ^= static_cast<uint8_t>(*p);
        hash *= 16777619u;
    }
    hash ^= consecutiveFailures * 2654435761u;
    hash *= 16777619u;
    return hash & 0xFFu;  // 0..255
}

inline uint32_t backoffWithJitterMs(uint32_t consecutiveFailures, uint32_t jitterSeed) {
    uint32_t base = backoffBaseMs(consecutiveFailures, 0);
    // jitterSeed 0 -> -20 %, 255 -> +20 % (approximately, integer math).
    int32_t pct = -20 + static_cast<int32_t>((jitterSeed & 0xFFu) * 40 / 255);
    int32_t adjusted = static_cast<int32_t>(base) + static_cast<int32_t>(base) * pct / 100;
    return adjusted < 0 ? 0 : static_cast<uint32_t>(adjusted);
}

inline uint32_t backoffForDeviceMs(const char* deviceId, uint32_t consecutiveFailures) {
    return backoffWithJitterMs(consecutiveFailures, jitterSeedFor(deviceId, consecutiveFailures));
}

}  // namespace connectivity
