#pragma once

#include <cstring>

// SCD40-specific observation classification (nelson-device-core T8).
// This is adapter knowledge, deliberately OUTSIDE the common monitor
// (ADR-0002): the SCD40's first measurement only arrives ~5 s after
// start_periodic_measurement, so "data_not_ready" inside the warmup window
// is normal operation — classifying it as error would be a false positive
// storm at every boot. The recovery probe/idle-restart mechanics live in
// Scd40Co2Sensor.cpp; this classifier only maps raw read results onto the
// observation vocabulary the monitor understands.
namespace sensors {

enum class ObservationKind { Valid, Neutral, Error, RecoveryAttempt };

inline ObservationKind classifyScd40Read(bool valid, const char* reason,
                                         uint32_t uptimeMs, uint32_t warmupEndUptimeMs) {
    if (valid) return ObservationKind::Valid;
    if (reason == nullptr) return ObservationKind::Error;
    if (std::strcmp(reason, "sensor_was_idle_restarted") == 0) {
        return ObservationKind::RecoveryAttempt;
    }
    if (std::strcmp(reason, "data_not_ready") == 0 && uptimeMs < warmupEndUptimeMs) {
        return ObservationKind::Neutral;
    }
    return ObservationKind::Error;
}

}  // namespace sensors
