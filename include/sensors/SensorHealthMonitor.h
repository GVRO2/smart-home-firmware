#pragma once

#include <cstdint>

// Common sensor health state machine (nelson-device-core T8, ADR-0002).
// Receives observations from sensor-specific adapters — sensor recovery
// policy (what a recovery attempt IS, when to attempt it) stays in the
// adapter; this monitor only counts, classifies and exposes state.
//
// States (sad.md §5): INITIALIZING before the first valid reading; HEALTHY
// after it; DEGRADED at consecutiveErrors >= threshold; RECOVERING while the
// adapter works through recovery attempts; FAILED when the recovery budget
// is exhausted; DISABLED only by explicit configuration, terminal.
//
// Invariants: a valid observation always recovers to HEALTHY and resets the
// recovery budget — a sensor that self-heals is honestly healthy again.
// lastValidUptimeMs is only ever written by valid observations: errors never
// refresh it, so a stale reading can never masquerade as current (AC-05).
// A sensor that never produced a valid reading keeps lastValidUptimeMs == 0 —
// zero means "never", never an invented timestamp.
class SensorHealthMonitor {
public:
    struct Config {
        uint32_t degradedThreshold = 3;
        uint32_t recoveryBudget = 2;
    };

    enum class State { Initializing, Healthy, Degraded, Recovering, Failed, Disabled };

    explicit SensorHealthMonitor(Config config) : config_(config) {}

    void observe(bool valid, const char* errorCode, uint32_t uptimeMs) {
        if (state_ == State::Disabled) return;
        if (valid) {
            consecutiveErrors_ = 0;
            recoveryAttempts_ = 0;
            lastValidUptimeMs_ = uptimeMs;
            lastErrorCode_ = nullptr;
            state_ = State::Healthy;
            return;
        }
        ++consecutiveErrors_;
        lastErrorCode_ = errorCode;
        if (recoveryAttempts_ > 0 && recoveryAttempts_ >= config_.recoveryBudget) {
            state_ = State::Failed;
        } else if (state_ == State::Recovering) {
            // still within the recovery budget: adapter keeps trying
        } else if (consecutiveErrors_ >= config_.degradedThreshold) {
            state_ = State::Degraded;
        }
    }

    void noteRecoveryAttempt(uint32_t) {
        if (state_ == State::Disabled) return;
        ++recoveryAttempts_;
        state_ = State::Recovering;
    }

    void disable() { state_ = State::Disabled; }

    State state() const { return state_; }

    const char* stateName() const { return stateNameFor(state_); }

    static const char* stateNameFor(State state) {
        switch (state) {
            case State::Initializing: return "INITIALIZING";
            case State::Healthy:      return "HEALTHY";
            case State::Degraded:     return "DEGRADED";
            case State::Recovering:   return "RECOVERING";
            case State::Failed:       return "FAILED";
            case State::Disabled:     return "DISABLED";
        }
        return "INITIALIZING";
    }

    uint32_t consecutiveErrors() const { return consecutiveErrors_; }
    uint32_t recoveryAttempts() const { return recoveryAttempts_; }
    uint32_t lastValidUptimeMs() const { return lastValidUptimeMs_; }
    const char* lastErrorCode() const { return lastErrorCode_; }

private:
    Config config_;
    State state_ = State::Initializing;
    uint32_t consecutiveErrors_ = 0;
    uint32_t recoveryAttempts_ = 0;
    uint32_t lastValidUptimeMs_ = 0;
    const char* lastErrorCode_ = nullptr;
};
