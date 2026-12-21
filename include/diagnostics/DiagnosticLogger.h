#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <deque>
#include <string>

#include "diagnostics/DiagnosticEvent.h"
#include "diagnostics/ILogSink.h"
#include "diagnostics/RedactionPolicy.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"

// Structured diagnostic logger core (nelson-device-core T6, contract v2.0).
//
// record() redacts, merges duplicates and enqueues in bounded time — it never
// blocks and never performs I/O. loopDrain() serializes at most maxRecords
// per pass with the full v2.0 envelope (sequence assigned in publish order)
// and fans each record out to every registered sink. When the queue is full
// the incoming event is dropped and counted: loss is always accounted, never
// silent. ERROR level routes to diagnostics/errors, everything else to
// diagnostics/logs, matching the retention classes of the contract.
//
// Field caps (memory bounding): component 48, code 48, message 240 chars.
// Serialized payloads are hard-capped at the contract limit of 512 bytes by
// progressive message truncation at drain time.
class DiagnosticLogger {
public:
    static constexpr size_t kDefaultQueueCapacity = 8;
    static constexpr size_t kMaxSinks = 4;
    static constexpr size_t kMaxComponentLen = 48;
    static constexpr size_t kMaxCodeLen = 48;
    static constexpr size_t kMaxMessageLen = 240;
    static constexpr size_t kMaxPayloadBytes = 512;

    DiagnosticLogger(const DeviceIdentity& device, const FirmwareIdentity& firmware,
                     BootIdentity& boot, uint32_t (*uptimeMsSupplier)(),
                     size_t queueCapacity = kDefaultQueueCapacity)
        : device_(device),
          firmware_(firmware),
          boot_(boot),
          uptimeMsSupplier_(uptimeMsSupplier),
          queueCapacity_(queueCapacity) {}

    bool addSink(ILogSink* sink) {
        if (sink == nullptr || sinkCount_ >= kMaxSinks) return false;
        sinks_[sinkCount_++] = sink;
        return true;
    }

    void setTimeSynchronized(bool synchronized, const std::string& isoUtc = "") {
        timeSynchronized_ = synchronized;
        occurredAt_ = isoUtc;
    }

    void record(const DiagnosticEvent& input) {
        DiagnosticEvent event;
        event.level = input.level;
        event.repeatCount = input.repeatCount;
        event.component = redaction::redactText(input.component).substr(0, kMaxComponentLen);
        event.code = redaction::redactText(input.code).substr(0, kMaxCodeLen);
        event.message = redaction::redactText(input.message).substr(0, kMaxMessageLen);

        for (DiagnosticEvent& queued : queue_) {
            if (queued.component == event.component && queued.code == event.code &&
                queued.level == event.level) {
                queued.repeatCount += event.repeatCount;
                return;
            }
        }
        if (queue_.size() >= queueCapacity_) {
            ++droppedCount_;
            return;
        }
        queue_.push_back(event);
    }

    size_t loopDrain(size_t maxRecords) {
        size_t drained = 0;
        while (drained < maxRecords && !queue_.empty()) {
            DiagnosticEvent event = queue_.front();
            queue_.pop_front();
            LogRecord record;
            record.level = event.level;
            record.topic = topicForLevel(event.level);
            record.payload = serialize(event);
            for (size_t i = 0; i < sinkCount_; ++i) {
                sinks_[i]->write(record);
            }
            ++drained;
        }
        return drained;
    }

    uint32_t droppedCount() const { return droppedCount_; }
    size_t queuedCount() const { return queue_.size(); }

private:
    std::string topicForLevel(DiagnosticLevel level) const {
        std::string topic = "home/" + device_.room() + "/" + device_.deviceId() + "/diagnostics/";
        topic += (level == DiagnosticLevel::Error) ? "errors" : "logs";
        return topic;
    }

    std::string serialize(const DiagnosticEvent& event) const {
        std::string message = event.message;
        for (int attempt = 0; attempt < 10; ++attempt) {
            std::string payload = serializeWithMessage(event, message);
            if (payload.size() <= kMaxPayloadBytes) return payload;
            size_t nextLen = message.size() / 2;
            if (nextLen == message.size()) {
                if (message.empty()) return payload;
                --nextLen;
            }
            message = message.substr(0, nextLen);
        }
        return serializeWithMessage(event, "");
    }

    std::string serializeWithMessage(const DiagnosticEvent& event,
                                     const std::string& message) const {
        JsonDocument doc;
        doc["schemaVersion"] = "2.0";
        doc["deviceId"] = device_.deviceId();
        doc["room"] = device_.room();
        doc["bootId"] = boot_.bootId();
        doc["sequence"] = boot_.nextSequence();
        doc["uptimeMs"] = uptimeMsSupplier_ != nullptr ? uptimeMsSupplier_() : 0;
        doc["firmwareVersion"] = firmware_.firmwareVersion();
        if (firmware_.hasCommitId()) {
            doc["commitId"] = firmware_.commitId();
        }
        doc["timeSynchronized"] = timeSynchronized_;
        if (timeSynchronized_ && !occurredAt_.empty()) {
            doc["occurredAt"] = occurredAt_;
        }
        doc["replay"] = false;
        doc["component"] = event.component;
        doc["level"] = diagnosticLevelToString(event.level);
        doc["code"] = event.code;
        doc["message"] = message;
        doc["repeatCount"] = event.repeatCount;

        std::string payload;
        serializeJson(doc, payload);
        return payload;
    }

    const DeviceIdentity& device_;
    const FirmwareIdentity& firmware_;
    BootIdentity& boot_;
    uint32_t (*uptimeMsSupplier_)();
    size_t queueCapacity_;
    std::deque<DiagnosticEvent> queue_;
    ILogSink* sinks_[kMaxSinks] = {};
    size_t sinkCount_ = 0;
    uint32_t droppedCount_ = 0;
    bool timeSynchronized_ = false;
    std::string occurredAt_;
};
