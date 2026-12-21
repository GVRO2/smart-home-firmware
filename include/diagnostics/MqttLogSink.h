#pragma once

#include <cstdint>

#include "IMqttClient.h"
#include "diagnostics/ILogSink.h"

// MQTT sink for diagnostic records (nelson-device-core T6). On publish
// failure it only increments a local counter — it never re-logs through the
// diagnostic pipeline (structural non-recursion: no logger reference exists
// here) and never blocks or retries synchronously. QoS 0 only, per the
// verified PubSubClient capability table (T2).
class MqttLogSink final : public ILogSink {
public:
    explicit MqttLogSink(IMqttClient& client) : client_(client) {}

    bool write(const LogRecord& record) override {
        if (!client_.connected() ||
            !client_.publish(record.topic.c_str(), record.payload.c_str())) {
            ++failureCount_;
            return false;
        }
        return true;
    }

    uint32_t failureCount() const { return failureCount_; }

private:
    IMqttClient& client_;
    uint32_t failureCount_ = 0;
};
