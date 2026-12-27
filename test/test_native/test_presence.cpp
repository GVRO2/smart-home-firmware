#include <unity.h>

#include <ArduinoJson.h>

#include <string>

#include "IMqttClient.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"
#include "sensors/PresenceReporter.h"
#include "sensors/PresenceTracker.h"

// Radar como presenca real (spec-lite-radar-presence.md, etapas 0-2).
// PresenceTracker: o RCWL-0516 mede MOVIMENTO, nao presenca. Ocupar e imediato
// no primeiro movimento; liberar exige a janela inteira sem nenhum movimento.
// PresenceReporter: PresenceV1 em home/{room}/{device}/presence, na transicao
// e como resumo a cada 60 s.

namespace {

class PresenceSpyMqtt final : public IMqttClient {
public:
    bool connectedValue = true;
    int publishCalls = 0;
    std::string lastTopic;
    std::string lastPayload;

    bool connected() override { return connectedValue; }
    bool connect(const char*, const char*, const char*) override { return true; }
    bool publish(const char* topic, const char* payload) override {
        ++publishCalls;
        lastTopic = topic;
        lastPayload = payload;
        return true;
    }
    bool subscribe(const char*) override { return true; }
    void setCallback(MqttMessageCallback) override {}
    void loop() override {}
    int state() override { return 0; }
};

constexpr uint32_t kClear = 300000;  // 5 min

}  // namespace

// ---------- tracker ----------

void shouldStartEmptyWithoutAnyMotion() {
    sensors::PresenceTracker tracker(kClear);
    TEST_ASSERT_FALSE(tracker.occupied());
    TEST_ASSERT_FALSE(tracker.hasSeenMotion());
    TEST_ASSERT_EQUAL_UINT32(0, tracker.motionEventCount());
}

void shouldOccupyImmediatelyOnFirstMotion() {
    sensors::PresenceTracker tracker(kClear);
    tracker.observe(true, true, 1000);
    TEST_ASSERT_TRUE(tracker.occupied());
    TEST_ASSERT_TRUE(tracker.motionActive());
    TEST_ASSERT_TRUE(tracker.hasSeenMotion());
    TEST_ASSERT_EQUAL_UINT32(1000, tracker.lastMotionUptimeMs());
}

void shouldStayOccupiedBeforeClearWindowEnds() {
    sensors::PresenceTracker tracker(kClear);
    tracker.observe(true, true, 1000);
    tracker.observe(true, false, 1200);
    tracker.observe(true, false, 1000 + kClear - 1);
    TEST_ASSERT_TRUE(tracker.occupied());
    TEST_ASSERT_FALSE(tracker.motionActive());
}

void shouldReleaseAfterFullWindowWithoutMotion() {
    sensors::PresenceTracker tracker(kClear);
    tracker.observe(true, true, 1000);
    tracker.observe(true, false, 1000 + kClear);
    TEST_ASSERT_FALSE(tracker.occupied());
    TEST_ASSERT_TRUE(tracker.hasSeenMotion());
}

void shouldRestartClearWindowOnAnyMotion() {
    sensors::PresenceTracker tracker(kClear);
    tracker.observe(true, true, 1000);
    tracker.observe(true, false, 2000);
    tracker.observe(true, true, 200000);
    tracker.observe(true, false, 1000 + kClear + 10);
    TEST_ASSERT_TRUE(tracker.occupied());
    tracker.observe(true, false, 200000 + kClear);
    TEST_ASSERT_FALSE(tracker.occupied());
}

void shouldCountWindowFromLastHighSample() {
    // Sinal segurado em alto conta como movimento continuo: a janela comeca
    // quando o pino solta, nao no primeiro disparo.
    sensors::PresenceTracker tracker(kClear);
    tracker.observe(true, true, 1000);
    tracker.observe(true, true, 50000);
    tracker.observe(true, false, 1000 + kClear);
    TEST_ASSERT_TRUE(tracker.occupied());
    TEST_ASSERT_EQUAL_UINT32(50000, tracker.lastMotionUptimeMs());
}

void shouldCountRisingEdgesNotHighSamples() {
    sensors::PresenceTracker tracker(kClear);
    tracker.observe(true, true, 1000);
    tracker.observe(true, true, 1200);
    tracker.observe(true, true, 1400);
    tracker.observe(true, false, 1600);
    tracker.observe(true, true, 1800);
    TEST_ASSERT_EQUAL_UINT32(2, tracker.motionEventCount());
}

void shouldTreatInvalidSampleAsNoMotion() {
    sensors::PresenceTracker tracker(kClear);
    tracker.observe(false, true, 1000);
    TEST_ASSERT_FALSE(tracker.occupied());
    TEST_ASSERT_FALSE(tracker.sensorValid());
    TEST_ASSERT_EQUAL_UINT32(0, tracker.motionEventCount());
}

void shouldReleaseAcrossMillisWraparound() {
    sensors::PresenceTracker tracker(kClear);
    const uint32_t nearWrap = 0xFFFFFFFFu - 1000u;
    tracker.observe(true, true, nearWrap);
    tracker.observe(true, false, nearWrap + 2000u);  // wrapped
    TEST_ASSERT_TRUE(tracker.occupied());
    tracker.observe(true, false, nearWrap + kClear);
    TEST_ASSERT_FALSE(tracker.occupied());
}

// ---------- reporter ----------

void shouldPublishPresenceOnFirstLoop() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0x1234u, 0x5678u);
    sensors::PresenceTracker tracker(kClear);
    sensors::PresenceReporter reporter(device, firmware, boot);
    PresenceSpyMqtt mqtt;

    TEST_ASSERT_TRUE(reporter.loop(5000, mqtt, tracker, true));
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/presence", mqtt.lastTopic.c_str());

    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, mqtt.lastPayload));
    TEST_ASSERT_EQUAL_STRING("2.0", doc["schemaVersion"]);
    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", doc["deviceId"]);
    TEST_ASSERT_FALSE(doc["occupied"].as<bool>());
    TEST_ASSERT_FALSE(doc["motionActive"].as<bool>());
    TEST_ASSERT_TRUE(doc["timeSynchronized"].as<bool>());
    TEST_ASSERT_EQUAL_UINT32(kClear, doc["clearAfterMs"].as<uint32_t>());
    TEST_ASSERT_EQUAL_UINT32(0, doc["motionEventCount"].as<uint32_t>());
    // Sem movimento visto: campo ausente, nunca um zero inventado.
    TEST_ASSERT_TRUE(doc["lastMotionUptimeMs"].isNull());
}

void shouldPublishImmediatelyOnOccupancyTransition() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0x1234u, 0x5678u);
    sensors::PresenceTracker tracker(kClear);
    sensors::PresenceReporter reporter(device, firmware, boot);
    PresenceSpyMqtt mqtt;

    reporter.loop(5000, mqtt, tracker, true);
    tracker.observe(true, true, 6000);
    TEST_ASSERT_TRUE(reporter.loop(6000, mqtt, tracker, true));
    TEST_ASSERT_EQUAL_INT(2, mqtt.publishCalls);

    JsonDocument doc;
    deserializeJson(doc, mqtt.lastPayload);
    TEST_ASSERT_TRUE(doc["occupied"].as<bool>());
    TEST_ASSERT_TRUE(doc["motionActive"].as<bool>());
    TEST_ASSERT_EQUAL_UINT32(6000, doc["lastMotionUptimeMs"].as<uint32_t>());
    TEST_ASSERT_EQUAL_UINT32(1, doc["motionEventCount"].as<uint32_t>());
}

void shouldNotRepublishUnchangedPresenceBeforeSummary() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0x1234u, 0x5678u);
    sensors::PresenceTracker tracker(kClear);
    sensors::PresenceReporter reporter(device, firmware, boot);
    PresenceSpyMqtt mqtt;

    reporter.loop(5000, mqtt, tracker, true);
    TEST_ASSERT_FALSE(reporter.loop(5000 + 59999, mqtt, tracker, true));
    TEST_ASSERT_TRUE(reporter.loop(5000 + 60000, mqtt, tracker, true));
    TEST_ASSERT_EQUAL_INT(2, mqtt.publishCalls);
}

void shouldRetryTransitionAfterReconnect() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0x1234u, 0x5678u);
    sensors::PresenceTracker tracker(kClear);
    sensors::PresenceReporter reporter(device, firmware, boot);
    PresenceSpyMqtt mqtt;

    reporter.loop(5000, mqtt, tracker, true);
    tracker.observe(true, true, 6000);
    mqtt.connectedValue = false;
    TEST_ASSERT_FALSE(reporter.loop(6000, mqtt, tracker, true));
    mqtt.connectedValue = true;
    TEST_ASSERT_TRUE(reporter.loop(7000, mqtt, tracker, true));
    JsonDocument doc;
    deserializeJson(doc, mqtt.lastPayload);
    TEST_ASSERT_TRUE(doc["occupied"].as<bool>());
}
