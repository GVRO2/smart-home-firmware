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

// Post-restart measurement window: after a successful idle-restart the first
// measurement can only exist ~5 s later (same measurement period as at boot).
// Production evidence (evidence-t8-reflash) showed the boot-only warmup was not
// enough: without a post-restart window every restart convicted itself
// instantly, burning the recovery budget before the first measurement was even
// possible — a RECOVERING<->FAILED flip-flop. The caller tracks the timestamp of
// the last successful restart observation and passes restartUptimeMs +
// kScd40PostRestartMeasurementWindowMs as suppressUntilUptimeMs. A FAILED
// restart must not open a window: the sensor was never actually restarted.
constexpr uint32_t kScd40PostRestartMeasurementWindowMs = 6000;

inline ObservationKind classifyScd40Read(bool valid, const char* reason,
                                         uint32_t uptimeMs, uint32_t warmupEndUptimeMs,
                                         uint32_t suppressUntilUptimeMs = 0) {
    if (valid) return ObservationKind::Valid;
    if (reason == nullptr) return ObservationKind::Error;
    if (std::strcmp(reason, "sensor_was_idle_restarted") == 0) {
        return ObservationKind::RecoveryAttempt;
    }
    if (std::strcmp(reason, "data_not_ready") == 0) {
        if (uptimeMs < warmupEndUptimeMs) return ObservationKind::Neutral;
        if (suppressUntilUptimeMs != 0 && uptimeMs < suppressUntilUptimeMs) {
            return ObservationKind::Neutral;
        }
    }
    return ObservationKind::Error;
}

}  // namespace sensors
