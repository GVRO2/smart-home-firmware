#include <unity.h>

#include <string>

#include "diagnostics/DiagnosticRingBuffer.h"
#include "diagnostics/ILogSink.h"
#include "IMqttClient.h"

// T7 — RAM ring buffer with accounted discard and replay. Pure logic tests:
// byte-budgeted capacity derived from the T1 heap measurement, drop-oldest
// for non-critical with monotonic droppedTotal, critical protection, replay
// ordering with replay=true marking and original sequence preservation, and
// lossless/no-duplicate replay behavior on publish failure.

namespace {

class StubMqttClient final : public IMqttClient {
public:
    bool connectedValue = true;
    bool publishResult = true;
    int publishCalls = 0;
    std::string lastTopic;
    std::string lastPayload;
    std::string allPayloads;

    bool connected() override { return connectedValue; }
    bool connect(const char*, const char*, const char*) override { return true; }
    bool publish(const char* topic, const char* payload) override {
        ++publishCalls;
        lastTopic = topic;
        lastPayload = payload;
        if (!publishResult) {
            return false;
        }
        allPayloads += payload;
        allPayloads += '\n';
        return publishResult;
    }
    bool subscribe(const char*) override { return true; }
    void setCallback(MqttMessageCallback) override {}
    void loop() override {}
    int state() override { return 0; }
};

LogRecord makeRecord(DiagnosticLevel level, size_t payloadSize, char fill = 'x') {
    LogRecord record;
    record.level = level;
    record.topic = (level == DiagnosticLevel::Error)
                       ? "home/bedroom/esp32-bedroom-01/diagnostics/errors"
                       : "home/bedroom/esp32-bedroom-01/diagnostics/logs";
    record.payload = std::string(payloadSize, fill);
    return record;
}

LogRecord makeJsonRecord(DiagnosticLevel level, uint32_t sequence) {
    LogRecord record;
    record.level = level;
    record.topic = "home/bedroom/esp32-bedroom-01/diagnostics/logs";
    record.payload = "{\"schemaVersion\":\"2.0\",\"deviceId\":\"esp32-bedroom-01\","
                     "\"bootId\":\"aaaaaaaabbbbbbbb\",\"sequence\":" + std::to_string(sequence) +
                     ",\"replay\":false,\"level\":\"INFO\",\"code\":\"evt\"}";
    return record;
}

}  // namespace

void shouldStoreOfferedRecordsWithinByteBudget() {
    DiagnosticRingBuffer ring(8192, "bedroom", "esp32-bedroom-01");
    ring.offer(makeRecord(DiagnosticLevel::Info, 200));
    ring.offer(makeRecord(DiagnosticLevel::Error, 300));
    TEST_ASSERT_EQUAL_size_t(2, ring.size());
    TEST_ASSERT_EQUAL_UINT32(0, ring.droppedTotal());
    TEST_ASSERT_TRUE(ring.bytesUsed() >= 500);
}

void shouldEvictOldestNonCriticalWhenOverBudget() {
    DiagnosticRingBuffer ring(1400, "bedroom", "esp32-bedroom-01");
    ring.offer(makeRecord(DiagnosticLevel::Info, 400, 'a'));
    ring.offer(makeRecord(DiagnosticLevel::Error, 400, 'b'));
    ring.offer(makeRecord(DiagnosticLevel::Info, 400, 'c'));
    TEST_ASSERT_EQUAL_size_t(3, ring.size());

    // This insert exceeds the budget: oldest NON-critical ('a') must go first,
    // even though the ERROR entry 'b' is older than 'c'.
    ring.offer(makeRecord(DiagnosticLevel::Info, 400, 'd'));
    TEST_ASSERT_EQUAL_UINT32(1, ring.droppedTotal());

    StubMqttClient mqtt;
    ring.replayBatch(mqtt, 8);
    TEST_ASSERT_EQUAL(std::string::npos, mqtt.allPayloads.find(std::string(400, 'a')));
    TEST_ASSERT_TRUE(mqtt.allPayloads.find(std::string(400, 'b')) != std::string::npos);
    TEST_ASSERT_TRUE(mqtt.allPayloads.find(std::string(400, 'c')) != std::string::npos);
    TEST_ASSERT_TRUE(mqtt.allPayloads.find(std::string(400, 'd')) != std::string::npos);
}

void shouldNeverEvictCriticalToAcceptNonCritical() {
    DiagnosticRingBuffer ring(1000, "bedroom", "esp32-bedroom-01");
    ring.offer(makeRecord(DiagnosticLevel::Error, 400));
    ring.offer(makeRecord(DiagnosticLevel::Error, 400));
    TEST_ASSERT_EQUAL_size_t(2, ring.size());

    // Ring full of critical entries: incoming non-critical must be dropped
    // without evicting any critical entry.
    ring.offer(makeRecord(DiagnosticLevel::Info, 400));
    TEST_ASSERT_EQUAL_size_t(2, ring.size());
    TEST_ASSERT_EQUAL_UINT32(1, ring.droppedTotal());
}

void shouldEvictOldestCriticalWhenCriticalArrivesAtAllCriticalFullRing() {
    DiagnosticRingBuffer ring(1000, "bedroom", "esp32-bedroom-01");
    ring.offer(makeRecord(DiagnosticLevel::Error, 400, 'a'));
    ring.offer(makeRecord(DiagnosticLevel::Error, 400, 'b'));

    ring.offer(makeRecord(DiagnosticLevel::Error, 400, 'c'));
    TEST_ASSERT_EQUAL_size_t(2, ring.size());
    TEST_ASSERT_EQUAL_UINT32(1, ring.droppedTotal());
    TEST_ASSERT_EQUAL_UINT32(1, ring.droppedCriticalTotal());

    StubMqttClient mqtt;
    ring.replayBatch(mqtt, 8);
    TEST_ASSERT_EQUAL(std::string::npos, mqtt.allPayloads.find(std::string(400, 'a')));
    TEST_ASSERT_TRUE(mqtt.allPayloads.find(std::string(400, 'b')) != std::string::npos);
    TEST_ASSERT_TRUE(mqtt.allPayloads.find(std::string(400, 'c')) != std::string::npos);
}

void shouldKeepDroppedTotalMonotonicWithinBoot() {
    DiagnosticRingBuffer ring(600, "bedroom", "esp32-bedroom-01");
    for (int i = 0; i < 10; ++i) {
        ring.offer(makeRecord(DiagnosticLevel::Info, 400));
    }
    uint32_t first = ring.droppedTotal();
    TEST_ASSERT_TRUE(first > 0);
    for (int i = 0; i < 10; ++i) {
        ring.offer(makeRecord(DiagnosticLevel::Info, 400));
    }
    TEST_ASSERT_TRUE(ring.droppedTotal() > first);
}

void shouldDropIncomingWhenSingleRecordExceedsEntireBudget() {
    DiagnosticRingBuffer ring(300, "bedroom", "esp32-bedroom-01");
    ring.offer(makeRecord(DiagnosticLevel::Info, 400));
    TEST_ASSERT_EQUAL_size_t(0, ring.size());
    TEST_ASSERT_EQUAL_UINT32(1, ring.droppedTotal());
}

void shouldReplayOldestFirstWithReplayTrueAndOriginalSequence() {
    DiagnosticRingBuffer ring(8192, "bedroom", "esp32-bedroom-01");
    ring.offer(makeJsonRecord(DiagnosticLevel::Info, 7));
    ring.offer(makeJsonRecord(DiagnosticLevel::Info, 8));

    StubMqttClient mqtt;
    size_t replayed = ring.replayBatch(mqtt, 8);
    TEST_ASSERT_EQUAL_size_t(2, replayed);
    TEST_ASSERT_EQUAL_size_t(0, ring.size());

    // Original sequence preserved — dedupe key (bootId, sequence) must survive.
    TEST_ASSERT_TRUE(mqtt.allPayloads.find("\"sequence\":7") != std::string::npos);
    TEST_ASSERT_TRUE(mqtt.allPayloads.find("\"sequence\":8") != std::string::npos);
    // Replay flag flipped, never duplicated per entry.
    TEST_ASSERT_EQUAL(std::string::npos, mqtt.allPayloads.find("\"replay\":false"));
    TEST_ASSERT_TRUE(mqtt.allPayloads.find("\"replay\":true") != std::string::npos);
    // Oldest first: sequence 7 appears before sequence 8.
    TEST_ASSERT_TRUE(mqtt.allPayloads.find("\"sequence\":7") < mqtt.allPayloads.find("\"sequence\":8"));
}

void shouldKeepEntryWhenReplayPublishFailsAndNotDuplicateOnRetry() {
    DiagnosticRingBuffer ring(8192, "bedroom", "esp32-bedroom-01");
    ring.offer(makeJsonRecord(DiagnosticLevel::Info, 7));
    ring.offer(makeJsonRecord(DiagnosticLevel::Info, 8));

    StubMqttClient mqtt;
    mqtt.publishResult = false;
    size_t replayed = ring.replayBatch(mqtt, 8);
    TEST_ASSERT_EQUAL_size_t(0, replayed);
    TEST_ASSERT_EQUAL_size_t(2, ring.size());  // nothing lost

    mqtt.publishResult = true;
    replayed = ring.replayBatch(mqtt, 8);
    TEST_ASSERT_EQUAL_size_t(2, replayed);
    TEST_ASSERT_EQUAL_size_t(0, ring.size());
    // Each entry published exactly once on success — no replay-driven duplicates.
    int occurrencesOf7 = 0;
    size_t pos = 0;
    while ((pos = mqtt.allPayloads.find("\"sequence\":7", pos)) != std::string::npos) {
        ++occurrencesOf7;
        ++pos;
    }
    TEST_ASSERT_EQUAL(1, occurrencesOf7);
}

void shouldNotAttemptReplayWhenMqttDisconnected() {
    DiagnosticRingBuffer ring(8192, "bedroom", "esp32-bedroom-01");
    ring.offer(makeJsonRecord(DiagnosticLevel::Info, 7));

    StubMqttClient mqtt;
    mqtt.connectedValue = false;
    size_t replayed = ring.replayBatch(mqtt, 8);
    TEST_ASSERT_EQUAL_size_t(0, replayed);
    TEST_ASSERT_EQUAL(0, mqtt.publishCalls);
    TEST_ASSERT_EQUAL_size_t(1, ring.size());
}

void shouldBoundReplayBatchPerPass() {
    DiagnosticRingBuffer ring(8192, "bedroom", "esp32-bedroom-01");
    for (int i = 0; i < 6; ++i) {
        ring.offer(makeJsonRecord(DiagnosticLevel::Info, i + 1));
    }
    StubMqttClient mqtt;
    size_t replayed = ring.replayBatch(mqtt, 2);
    TEST_ASSERT_EQUAL_size_t(2, replayed);
    TEST_ASSERT_EQUAL_size_t(4, ring.size());
}

void shouldRouteReplayToOriginalLevelTopic() {
    DiagnosticRingBuffer ring(8192, "bedroom", "esp32-bedroom-01");
    ring.offer(makeJsonRecord(DiagnosticLevel::Error, 3));

    StubMqttClient mqtt;
    ring.replayBatch(mqtt, 1);
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/diagnostics/errors",
                             mqtt.lastTopic.c_str());
}

void shouldAccountBytesIncludingPerEntryOverhead() {
    DiagnosticRingBuffer ring(8192, "bedroom", "esp32-bedroom-01");
    ring.offer(makeRecord(DiagnosticLevel::Info, 100));
    // bytesUsed must exceed raw payload: per-entry overhead is accounted.
    TEST_ASSERT_TRUE(ring.bytesUsed() > 100);
}
