#include <unity.h>

#include <ArduinoJson.h>

#include <string>

#include "connectivity/AvailabilityPublisher.h"
#include "connectivity/DeviceHealthResolver.h"
#include "connectivity/HeartbeatPublisher.h"
#include "connectivity/ReconnectBackoff.h"
#include "diagnostics/ConnectivityEventTracker.h"
#include "IMqttClient.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"

// T9 — connectivity supervision: heartbeat, LWT availability, reconnect
// backoff. Pure logic tests: payload shapes within contract v2.0 limits,
// 15 s heartbeat cadence, independent availability/health/operation fields,
// backoff progression with bounded jitter, shared monotonic sequence.

namespace {

class SpyMqttClient final : public IMqttClient {
public:
    bool connectedValue = true;
    int publishCalls = 0;
    int retainedPublishCalls = 0;
    std::string lastTopic;
    std::string lastPayload;
    std::string lastRetainedTopic;
    std::string lastRetainedPayload;

    bool publishResult = true;

    bool connected() override { return connectedValue; }
    bool connect(const char*, const char*, const char*) override { return true; }
    bool publish(const char* topic, const char* payload) override {
        ++publishCalls;
        lastTopic = topic;
        lastPayload = payload;
        return publishResult;
    }
    bool publishRetained(const char* topic, const char* payload) override {
        ++retainedPublishCalls;
        lastRetainedTopic = topic;
        lastRetainedPayload = payload;
        return true;
    }
    bool subscribe(const char*) override { return true; }
    void setCallback(MqttMessageCallback) override {}
    void loop() override {}
    int state() override { return 0; }
};

uint32_t supervisionFakeMillis = 0;
uint32_t supervisionUptime() {
    return supervisionFakeMillis;
}

struct IdentityFixture {
    DeviceIdentity device{"esp32-bedroom-01", "bedroom"};
    FirmwareIdentity firmware;
    BootIdentity boot{0xDEADBEEFu, 0x01020304u};
};

void parseConnectivityJson(const std::string& payload, JsonDocument& doc) {
    TEST_ASSERT_FALSE_MESSAGE(deserializeJson(doc, payload), "payload must be valid JSON");
}

}  // namespace

// ---------- ReconnectBackoff ----------

void shouldDoubleBackoffFromOneSecondBase() {
    TEST_ASSERT_EQUAL_UINT32(1000, connectivity::backoffBaseMs(0, 0));
    TEST_ASSERT_EQUAL_UINT32(2000, connectivity::backoffBaseMs(1, 0));
    TEST_ASSERT_EQUAL_UINT32(4000, connectivity::backoffBaseMs(2, 0));
    TEST_ASSERT_EQUAL_UINT32(8000, connectivity::backoffBaseMs(3, 0));
}

void shouldCapBackoffAtThirtySeconds() {
    TEST_ASSERT_EQUAL_UINT32(30000, connectivity::backoffBaseMs(10, 0));
    TEST_ASSERT_EQUAL_UINT32(30000, connectivity::backoffBaseMs(30, 0));
}

void shouldApplyJitterWithinTwentyPercentDeterministically() {
    // jitter=0 -> -20%, jitter=max -> +20%; deterministic per input.
    uint32_t noJitter = connectivity::backoffWithJitterMs(4, 0);
    uint32_t maxJitter = connectivity::backoffWithJitterMs(4, 255);
    TEST_ASSERT_EQUAL_UINT32(12800, noJitter);   // 16000 * 0.8
    TEST_ASSERT_EQUAL_UINT32(19200, maxJitter);  // 16000 * 1.2
    TEST_ASSERT_EQUAL_UINT32(noJitter, connectivity::backoffWithJitterMs(4, 0));
}

void shouldDecorrelateJitterPerDevice() {
    uint32_t a = connectivity::jitterSeedFor("esp32-bedroom-01", 3);
    uint32_t b = connectivity::jitterSeedFor("esp32-living-02", 3);
    TEST_ASSERT_NOT_EQUAL(a, b);
    // Same device+failure count is stable within the boot.
    TEST_ASSERT_EQUAL_UINT32(a, connectivity::jitterSeedFor("esp32-bedroom-01", 3));
}

// ---------- DeviceHealthResolver ----------

void shouldResolveHealthyWhenNoFaults() {
    connectivity::HealthInputs inputs;
    TEST_ASSERT_EQUAL_STRING("HEALTHY", connectivity::resolveHealth(inputs));
}

void shouldResolveDegradedOnSensorFault() {
    connectivity::HealthInputs inputs;
    inputs.sensorFault = true;
    TEST_ASSERT_EQUAL_STRING("DEGRADED", connectivity::resolveHealth(inputs));
}

void shouldResolveDegradedOnMqttLossWithWifiUp() {
    connectivity::HealthInputs inputs;
    inputs.wifiConnected = true;
    inputs.mqttConnected = false;
    TEST_ASSERT_EQUAL_STRING("DEGRADED", connectivity::resolveHealth(inputs));
}

void shouldResolveOperationRunningInV1() {
    connectivity::HealthInputs inputs;
    TEST_ASSERT_EQUAL_STRING("RUNNING", connectivity::resolveOperation(inputs));
}

// ---------- HeartbeatPublisher ----------

void shouldPublishHeartbeatWithFullEnvelopeAndIndependentFields() {
    supervisionFakeMillis = 60000;
    IdentityFixture ids;
    SpyMqttClient mqtt;
    connectivity::HeartbeatPublisher heartbeat(ids.device, ids.firmware, ids.boot, &supervisionUptime);

    connectivity::HealthInputs inputs;
    inputs.mqttConnected = true;
    inputs.wifiConnected = true;
    heartbeat.loop(60000, mqtt, inputs);

    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/status/heartbeat", mqtt.lastTopic.c_str());

    JsonDocument doc;
    parseConnectivityJson(mqtt.lastPayload, doc);
    TEST_ASSERT_EQUAL_STRING("2.0", doc["schemaVersion"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", doc["deviceId"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("01020304deadbeef", doc["bootId"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("HEALTHY", doc["health"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("RUNNING", doc["operation"].as<const char*>());
    TEST_ASSERT_EQUAL_UINT32(60000, doc["uptimeMs"].as<uint32_t>());
    TEST_ASSERT_FALSE(doc["replay"].as<bool>());
    // Heartbeat has no availability field: independent states, never a merged enum.
    TEST_ASSERT_TRUE(doc["availability"].isNull());
    TEST_ASSERT_LESS_OR_EQUAL(256, mqtt.lastPayload.size());
}

void shouldPublishHeartbeatEvery15SecondsNotFaster() {
    IdentityFixture ids;
    SpyMqttClient mqtt;
    connectivity::HeartbeatPublisher heartbeat(ids.device, ids.firmware, ids.boot, &supervisionUptime);
    connectivity::HealthInputs inputs;

    heartbeat.loop(1000, mqtt, inputs);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);
    heartbeat.loop(5000, mqtt, inputs);
    heartbeat.loop(15999, mqtt, inputs);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);  // too soon: suppressed
    heartbeat.loop(16000, mqtt, inputs);
    TEST_ASSERT_EQUAL(2, mqtt.publishCalls);  // 15 s elapsed
}

void shouldNotPublishHeartbeatWhenMqttDisconnected() {
    IdentityFixture ids;
    SpyMqttClient mqtt;
    mqtt.connectedValue = false;
    connectivity::HeartbeatPublisher heartbeat(ids.device, ids.firmware, ids.boot, &supervisionUptime);
    connectivity::HealthInputs inputs;

    heartbeat.loop(1000, mqtt, inputs);
    TEST_ASSERT_EQUAL(0, mqtt.publishCalls);
}

void shouldReflectDegradedHealthInHeartbeat() {
    IdentityFixture ids;
    SpyMqttClient mqtt;
    connectivity::HeartbeatPublisher heartbeat(ids.device, ids.firmware, ids.boot, &supervisionUptime);
    connectivity::HealthInputs inputs;
    inputs.sensorFault = true;

    heartbeat.loop(1000, mqtt, inputs);
    JsonDocument doc;
    parseConnectivityJson(mqtt.lastPayload, doc);
    TEST_ASSERT_EQUAL_STRING("DEGRADED", doc["health"].as<const char*>());
}

void shouldSuppressImmediateRetryAfterFailedHeartbeatPublish() {
    IdentityFixture ids;
    SpyMqttClient mqtt;
    mqtt.publishResult = false;  // publish reports failure (bytes may still leak on the wire)
    connectivity::HeartbeatPublisher heartbeat(ids.device, ids.firmware, ids.boot, &supervisionUptime);
    connectivity::HealthInputs inputs;

    heartbeat.loop(15000, mqtt, inputs);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);  // first attempt made
    // Rapid loop iterations must NOT retry immediately — this is what caused
    // the duplicate initial heartbeat observed in the T9 physical rehearsal.
    heartbeat.loop(16200, mqtt, inputs);
    heartbeat.loop(17400, mqtt, inputs);
    heartbeat.loop(19999, mqtt, inputs);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);  // still suppressed
    heartbeat.loop(20000, mqtt, inputs);
    TEST_ASSERT_EQUAL(2, mqtt.publishCalls);  // retry allowed after suppression window
}

void shouldResumeNormalCadenceAfterSuccessfulHeartbeatRetry() {
    IdentityFixture ids;
    SpyMqttClient mqtt;
    connectivity::HeartbeatPublisher heartbeat(ids.device, ids.firmware, ids.boot, &supervisionUptime);
    connectivity::HealthInputs inputs;

    mqtt.publishResult = false;
    heartbeat.loop(15000, mqtt, inputs);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);
    mqtt.publishResult = true;
    heartbeat.loop(20000, mqtt, inputs);
    TEST_ASSERT_EQUAL(2, mqtt.publishCalls);  // retry succeeds
    // From here the normal 15 s cadence is anchored at the success, not before.
    heartbeat.loop(34999, mqtt, inputs);
    TEST_ASSERT_EQUAL(2, mqtt.publishCalls);
    heartbeat.loop(35000, mqtt, inputs);
    TEST_ASSERT_EQUAL(3, mqtt.publishCalls);
}

void shouldReportTimeSynchronizedFalseBeforeNtpSync() {
    IdentityFixture ids;
    SpyMqttClient mqtt;
    connectivity::HeartbeatPublisher heartbeat(ids.device, ids.firmware, ids.boot, &supervisionUptime);
    connectivity::HealthInputs inputs;

    heartbeat.loop(1000, mqtt, inputs);
    JsonDocument doc;
    parseConnectivityJson(mqtt.lastPayload, doc);
    TEST_ASSERT_FALSE(doc["timeSynchronized"].as<bool>());
}

void shouldReportTimeSynchronizedTrueAfterNtpSync() {
    IdentityFixture ids;
    SpyMqttClient mqtt;
    connectivity::HeartbeatPublisher heartbeat(ids.device, ids.firmware, ids.boot, &supervisionUptime);
    connectivity::HealthInputs inputs;

    heartbeat.setTimeSynchronized(true);
    heartbeat.loop(1000, mqtt, inputs);
    JsonDocument doc;
    parseConnectivityJson(mqtt.lastPayload, doc);
    TEST_ASSERT_TRUE(doc["timeSynchronized"].as<bool>());
}

// ---------- ConnectivityEventTracker ----------

void shouldNotEmitOnFirstWifiObservation() {
    DiagnosticEvent event;
    diagnostics::ConnectivityEventTracker trackerUp;
    TEST_ASSERT_FALSE(trackerUp.trackWifi(true, event));
    diagnostics::ConnectivityEventTracker trackerDown;
    TEST_ASSERT_FALSE(trackerDown.trackWifi(false, event));
}

void shouldEmitWifiConnectedAndDisconnectedOnTransitions() {
    diagnostics::ConnectivityEventTracker tracker;
    DiagnosticEvent event;
    tracker.trackWifi(true, event);  // first observation: silent

    TEST_ASSERT_FALSE(tracker.trackWifi(true, event));  // steady: silent
    TEST_ASSERT_TRUE(tracker.trackWifi(false, event));  // drop
    TEST_ASSERT_EQUAL_STRING("connectivity", event.component.c_str());
    TEST_ASSERT_EQUAL_STRING("wifi_disconnected", event.code.c_str());
    TEST_ASSERT_TRUE(event.level == DiagnosticLevel::Warn);
    TEST_ASSERT_TRUE(tracker.trackWifi(true, event));   // regain
    TEST_ASSERT_EQUAL_STRING("wifi_connected", event.code.c_str());
    TEST_ASSERT_TRUE(event.level == DiagnosticLevel::Info);
}

void shouldEmitMqttDisconnectedWithErrno() {
    diagnostics::ConnectivityEventTracker tracker;
    DiagnosticEvent event;
    tracker.trackMqtt(true, 0, event);  // first observation: silent

    TEST_ASSERT_TRUE(tracker.trackMqtt(false, -3, event));  // connection lost
    TEST_ASSERT_EQUAL_STRING("mqtt_disconnected", event.code.c_str());
    TEST_ASSERT_TRUE(event.level == DiagnosticLevel::Warn);
    // The errno must be visible in the message for remote debugging.
    TEST_ASSERT_NOT_EQUAL(std::string::npos, event.message.find("-3"));
    TEST_ASSERT_TRUE(tracker.trackMqtt(true, 0, event));
    TEST_ASSERT_EQUAL_STRING("mqtt_connected", event.code.c_str());
    TEST_ASSERT_TRUE(event.level == DiagnosticLevel::Info);
}

void shouldBuildSensorTransitionEventWithStates() {
    DiagnosticEvent event = diagnostics::buildSensorTransitionEvent("scd40", "HEALTHY", "DEGRADED");
    TEST_ASSERT_EQUAL_STRING("sensor/scd40", event.component.c_str());
    TEST_ASSERT_EQUAL_STRING("state_transition", event.code.c_str());
    TEST_ASSERT_TRUE(event.level == DiagnosticLevel::Warn);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, event.message.find("HEALTHY"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, event.message.find("DEGRADED"));
}

void shouldEscalateSensorTransitionToErrorWhenFailed() {
    DiagnosticEvent event = diagnostics::buildSensorTransitionEvent("scd40", "RECOVERING", "FAILED");
    TEST_ASSERT_TRUE(event.level == DiagnosticLevel::Error);
    DiagnosticEvent ok = diagnostics::buildSensorTransitionEvent("scd40", "DEGRADED", "HEALTHY");
    TEST_ASSERT_TRUE(ok.level == DiagnosticLevel::Info);
}

// ---------- AvailabilityPublisher ----------

void shouldBuildOnlineAvailabilityWithUptimeAndCause() {
    supervisionFakeMillis = 42000;
    IdentityFixture ids;
    std::string payload = connectivity::buildAvailabilityPayload(
        ids.device, ids.firmware, ids.boot, &supervisionUptime, "ONLINE", "connect");

    JsonDocument doc;
    parseConnectivityJson(payload, doc);
    TEST_ASSERT_EQUAL_STRING("ONLINE", doc["availability"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("connect", doc["cause"].as<const char*>());
    TEST_ASSERT_EQUAL_UINT32(42000, doc["uptimeMs"].as<uint32_t>());
    TEST_ASSERT_TRUE(doc["health"].isNull());  // independent fields, never merged
    TEST_ASSERT_LESS_OR_EQUAL(256, payload.size());
}

void shouldBuildLwtPayloadOfflineWithoutUptime() {
    IdentityFixture ids;
    std::string payload = connectivity::buildLwtPayload(ids.device, ids.firmware, ids.boot);

    JsonDocument doc;
    parseConnectivityJson(payload, doc);
    TEST_ASSERT_EQUAL_STRING("OFFLINE", doc["availability"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("lwt", doc["cause"].as<const char*>());
    // Contract §6: LWT is pre-configured without a trustworthy timestamp.
    TEST_ASSERT_TRUE(doc["uptimeMs"].isNull());
    TEST_ASSERT_TRUE(doc["occurredAt"].isNull());
    TEST_ASSERT_EQUAL_STRING("01020304deadbeef", doc["bootId"].as<const char*>());
    TEST_ASSERT_FALSE(doc["sequence"].isNull());  // real sequence, unique per boot
    TEST_ASSERT_LESS_OR_EQUAL(256, payload.size());
}

void shouldConsumeDistinctSequencesAcrossPayloadTypes() {
    IdentityFixture ids;
    connectivity::buildLwtPayload(ids.device, ids.firmware, ids.boot);
    std::string online = connectivity::buildAvailabilityPayload(
        ids.device, ids.firmware, ids.boot, &supervisionUptime, "ONLINE", "connect");

    JsonDocument doc;
    parseConnectivityJson(online, doc);
    TEST_ASSERT_EQUAL_UINT32(2, doc["sequence"].as<uint32_t>());  // LWT consumed 1
}

void shouldPublishOnlineAvailabilityRetainedOnConnect() {
    IdentityFixture ids;
    SpyMqttClient mqtt;
    bool ok = connectivity::publishOnlineAvailability(
        mqtt, ids.device, ids.firmware, ids.boot, &supervisionUptime);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL(1, mqtt.retainedPublishCalls);
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/status/availability",
                             mqtt.lastRetainedTopic.c_str());
}
