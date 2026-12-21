#include <unity.h>

#include <ArduinoJson.h>

#include <string>
#include <vector>

#include "diagnostics/DiagnosticLogger.h"
#include "diagnostics/ILogSink.h"
#include "diagnostics/MqttLogSink.h"
#include "IMqttClient.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"

// T6 — structured logger with redaction and bounded fan-out. Pure logic tests:
// v2.0 envelope shape, level routing, redaction, bounded queue accounting,
// MQTT sink failure isolation (no recursion, no blocking) and repeat merging.

namespace {

class CapturingSink final : public ILogSink {
public:
    std::vector<std::string> topics;
    std::vector<std::string> payloads;
    bool writeResult = true;

    bool write(const LogRecord& record) override {
        topics.push_back(record.topic);
        payloads.push_back(record.payload);
        return writeResult;
    }
};

class FailingMqttClient final : public IMqttClient {
public:
    bool publishResult = false;
    int publishCalls = 0;

    bool connected() override { return true; }
    bool connect(const char*, const char*, const char*) override { return true; }
    bool publish(const char*, const char*) override {
        ++publishCalls;
        return publishResult;
    }
    bool subscribe(const char*) override { return true; }
    void setCallback(MqttMessageCallback) override {}
    void loop() override {}
    int state() override { return 0; }
};

uint32_t fakeMillisValue = 0;
uint32_t fakeMillis() {
    return fakeMillisValue;
}

struct LoggerFixture {
    DeviceIdentity device{"esp32-bedroom-01", "bedroom"};
    FirmwareIdentity firmware;
    BootIdentity boot{0x11111111u, 0x22222222u};
    CapturingSink sink;
    DiagnosticLogger logger{device, firmware, boot, &fakeMillis, 8};

    LoggerFixture() {
        logger.addSink(&sink);
    }

    std::string drainOnePayload() {
        logger.loopDrain(8);
        return sink.payloads.empty() ? std::string() : sink.payloads.back();
    }
};

DiagnosticEvent makeEvent(const char* component, DiagnosticLevel level,
                          const char* code, const char* message) {
    DiagnosticEvent event;
    event.component = component;
    event.level = level;
    event.code = code;
    event.message = message;
    return event;
}

void parseJson(const std::string& payload, JsonDocument& doc) {
    DeserializationError error = deserializeJson(doc, payload);
    TEST_ASSERT_FALSE_MESSAGE(error, "payload must be valid JSON");
}

}  // namespace

void shouldSerializeEventWithFullV2Envelope() {
    fakeMillisValue = 12345;
    LoggerFixture fixture;
    fixture.logger.record(makeEvent("mqtt", DiagnosticLevel::Info, "connected", "broker session up"));
    std::string payload = fixture.drainOnePayload();
    TEST_ASSERT_FALSE(payload.empty());

    JsonDocument doc;
    parseJson(payload, doc);
    TEST_ASSERT_EQUAL_STRING("2.0", doc["schemaVersion"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", doc["deviceId"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("bedroom", doc["room"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("2222222211111111", doc["bootId"].as<const char*>());
    TEST_ASSERT_EQUAL_UINT32(1, doc["sequence"].as<uint32_t>());
    TEST_ASSERT_EQUAL_UINT32(12345, doc["uptimeMs"].as<uint32_t>());
    TEST_ASSERT_EQUAL_STRING("0.1.0", doc["firmwareVersion"].as<const char*>());
    TEST_ASSERT_FALSE(doc["timeSynchronized"].as<bool>());
    TEST_ASSERT_FALSE(doc["replay"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("mqtt", doc["component"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("INFO", doc["level"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("connected", doc["code"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("broker session up", doc["message"].as<const char*>());
    TEST_ASSERT_EQUAL_UINT32(1, doc["repeatCount"].as<uint32_t>());
}

void shouldIncrementSequenceAcrossDrainedEvents() {
    LoggerFixture fixture;
    fixture.logger.record(makeEvent("a", DiagnosticLevel::Info, "one", "first"));
    fixture.logger.record(makeEvent("b", DiagnosticLevel::Warn, "two", "second"));
    fixture.logger.loopDrain(8);
    TEST_ASSERT_EQUAL_size_t(2, fixture.sink.payloads.size());

    JsonDocument first;
    JsonDocument second;
    parseJson(fixture.sink.payloads[0], first);
    parseJson(fixture.sink.payloads[1], second);
    TEST_ASSERT_EQUAL_UINT32(1, first["sequence"].as<uint32_t>());
    TEST_ASSERT_EQUAL_UINT32(2, second["sequence"].as<uint32_t>());
}

void shouldRouteByLevelToErrorsOrLogsTopic() {
    LoggerFixture fixture;
    fixture.logger.record(makeEvent("mqtt", DiagnosticLevel::Error, "publish_failed", "socket write error"));
    fixture.logger.record(makeEvent("sensor", DiagnosticLevel::Warn, "read_retry", "retrying"));
    fixture.logger.record(makeEvent("boot", DiagnosticLevel::Info, "boot_done", "up"));
    fixture.logger.loopDrain(8);
    TEST_ASSERT_EQUAL_size_t(3, fixture.sink.topics.size());
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/diagnostics/errors",
                             fixture.sink.topics[0].c_str());
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/diagnostics/logs",
                             fixture.sink.topics[1].c_str());
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/diagnostics/logs",
                             fixture.sink.topics[2].c_str());
}

void shouldRedactSecretsFromEventMessageBeforeFanOut() {
    LoggerFixture fixture;
    fixture.logger.record(makeEvent(
        "net", DiagnosticLevel::Error, "auth_failed",
        "connect failed password=hunter2 ssid=MyHomeWifi token=abcd1234 ip=192.168.1.4 serial=a1b2c3d4e5f6"));
    std::string payload = fixture.drainOnePayload();
    TEST_ASSERT_FALSE(payload.empty());

    TEST_ASSERT_EQUAL(std::string::npos, payload.find("hunter2"));
    TEST_ASSERT_EQUAL(std::string::npos, payload.find("MyHomeWifi"));
    TEST_ASSERT_EQUAL(std::string::npos, payload.find("abcd1234"));
    TEST_ASSERT_EQUAL(std::string::npos, payload.find("192.168.1.4"));
    TEST_ASSERT_EQUAL(std::string::npos, payload.find("a1b2c3d4e5f6"));
    TEST_ASSERT_TRUE(payload.find("<redacted>") != std::string::npos);
}

void shouldNotLeakSecretsThroughComponentOrCode() {
    LoggerFixture fixture;
    fixture.logger.record(makeEvent(
        "wifi-password=x", DiagnosticLevel::Warn, "ssid-HomeNet", "clean message"));
    std::string payload = fixture.drainOnePayload();
    TEST_ASSERT_EQUAL(std::string::npos, payload.find("password=x"));
    TEST_ASSERT_EQUAL(std::string::npos, payload.find("HomeNet"));
}

void shouldDropAndCountWhenQueueIsFull() {
    LoggerFixture fixture;  // capacity 8
    for (int i = 0; i < 8; ++i) {
        std::string code = "evt" + std::to_string(i);
        fixture.logger.record(makeEvent("comp", DiagnosticLevel::Info, code.c_str(), "queued"));
    }
    fixture.logger.record(makeEvent("comp", DiagnosticLevel::Info, "overflow", "must drop"));
    fixture.logger.record(makeEvent("comp", DiagnosticLevel::Info, "overflow2", "must drop"));
    TEST_ASSERT_EQUAL_UINT32(2, fixture.logger.droppedCount());
    TEST_ASSERT_EQUAL_size_t(8, fixture.logger.queuedCount());
}

void shouldCountMqttSinkFailureLocallyWithoutRecursionOrBlocking() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0xAAAAu, 0xBBBBu);
    FailingMqttClient mqtt;
    MqttLogSink mqttSink(mqtt);
    DiagnosticLogger logger(device, firmware, boot, &fakeMillis, 8);
    logger.addSink(&mqttSink);

    logger.record(makeEvent("mqtt", DiagnosticLevel::Error, "publish_failed", "socket error"));
    size_t drained = logger.loopDrain(4);
    TEST_ASSERT_EQUAL_size_t(1, drained);
    TEST_ASSERT_EQUAL_UINT32(1, mqttSink.failureCount());
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);
    TEST_ASSERT_EQUAL_size_t(0, logger.queuedCount());
    TEST_ASSERT_EQUAL_UINT32(0, logger.droppedCount());

    // A failure must never generate recursive events nor block later collection.
    logger.record(makeEvent("sensor", DiagnosticLevel::Info, "read_ok", "still collecting"));
    drained = logger.loopDrain(4);
    TEST_ASSERT_EQUAL_size_t(1, drained);
    TEST_ASSERT_EQUAL_UINT32(2, mqttSink.failureCount());
    TEST_ASSERT_EQUAL(2, mqtt.publishCalls);
}

void shouldMergeRepeatedEventsIntoRepeatCount() {
    LoggerFixture fixture;
    fixture.logger.record(makeEvent("scd40", DiagnosticLevel::Warn, "read_error", "crc mismatch"));
    fixture.logger.record(makeEvent("scd40", DiagnosticLevel::Warn, "read_error", "crc mismatch"));
    fixture.logger.record(makeEvent("scd40", DiagnosticLevel::Warn, "read_error", "crc mismatch"));
    TEST_ASSERT_EQUAL_size_t(1, fixture.logger.queuedCount());

    std::string payload = fixture.drainOnePayload();
    JsonDocument doc;
    parseJson(payload, doc);
    TEST_ASSERT_EQUAL_UINT32(3, doc["repeatCount"].as<uint32_t>());
}

void shouldNotMergeEventsWithDifferentCodesOrLevels() {
    LoggerFixture fixture;
    fixture.logger.record(makeEvent("scd40", DiagnosticLevel::Warn, "read_error", "crc"));
    fixture.logger.record(makeEvent("scd40", DiagnosticLevel::Error, "read_error", "crc"));
    fixture.logger.record(makeEvent("scd40", DiagnosticLevel::Warn, "other_code", "crc"));
    TEST_ASSERT_EQUAL_size_t(3, fixture.logger.queuedCount());
}

void shouldTruncateOversizedMessageToFit512BytePayload() {
    LoggerFixture fixture;
    std::string huge(900, 'x');
    fixture.logger.record(makeEvent("audio", DiagnosticLevel::Error, "stream_fail", huge.c_str()));
    std::string payload = fixture.drainOnePayload();
    TEST_ASSERT_FALSE(payload.empty());
    TEST_ASSERT_LESS_OR_EQUAL(512, payload.size());

    JsonDocument doc;
    parseJson(payload, doc);
    TEST_ASSERT_TRUE(doc["message"].as<std::string>().size() < huge.size());
}

void shouldDrainAtMostMaxRecordsPerLoopPass() {
    LoggerFixture fixture;
    for (int i = 0; i < 6; ++i) {
        std::string code = "evt" + std::to_string(i);
        fixture.logger.record(makeEvent("comp", DiagnosticLevel::Info, code.c_str(), "x"));
    }
    size_t drained = fixture.logger.loopDrain(2);
    TEST_ASSERT_EQUAL_size_t(2, drained);
    TEST_ASSERT_EQUAL_size_t(4, fixture.logger.queuedCount());
}

void shouldIncludeOccurredAtOnlyWhenTimeSynchronized() {
    fakeMillisValue = 100;
    LoggerFixture fixture;
    fixture.logger.record(makeEvent("a", DiagnosticLevel::Info, "pre", "before sync"));
    std::string payloadBefore = fixture.drainOnePayload();
    TEST_ASSERT_EQUAL(std::string::npos, payloadBefore.find("occurredAt"));

    fixture.logger.setTimeSynchronized(true, "2026-12-21T10:00:00Z");
    fixture.logger.record(makeEvent("a", DiagnosticLevel::Info, "post", "after sync"));
    std::string payloadAfter = fixture.drainOnePayload();
    TEST_ASSERT_TRUE(payloadAfter.find("\"occurredAt\":\"2026-12-21T10:00:00Z\"") != std::string::npos);
    TEST_ASSERT_TRUE(payloadAfter.find("\"timeSynchronized\":true") != std::string::npos);
}

void shouldFanOutSingleEventToAllRegisteredSinks() {
    LoggerFixture fixture;
    CapturingSink second;
    fixture.logger.addSink(&second);
    fixture.logger.record(makeEvent("fan", DiagnosticLevel::Info, "out", "both"));
    fixture.logger.loopDrain(4);
    TEST_ASSERT_EQUAL_size_t(1, fixture.sink.payloads.size());
    TEST_ASSERT_EQUAL_size_t(1, second.payloads.size());
    TEST_ASSERT_EQUAL_STRING(fixture.sink.payloads[0].c_str(), second.payloads[0].c_str());
}

void shouldNeverProducePayloadLargerThan512BytesWithMaximalFields() {
    LoggerFixture fixture;
    std::string longComponent(60, 'c');
    std::string longCode(60, 'k');
    std::string longMessage(900, 'm');
    fixture.logger.record(makeEvent(longComponent.c_str(), DiagnosticLevel::Error,
                                    longCode.c_str(), longMessage.c_str()));
    std::string payload = fixture.drainOnePayload();
    TEST_ASSERT_FALSE(payload.empty());
    TEST_ASSERT_LESS_OR_EQUAL(512, payload.size());
}
