#include <unity.h>

#include <ArduinoJson.h>

#include <string>

#include "IMqttClient.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"
#include "sensors/Scd40ObservationClassifier.h"
#include "sensors/SensorHealthMonitor.h"
#include "sensors/SensorHealthReporter.h"

// T8 — sensor health monitor. Pure logic tests: state machine transitions
// (INITIALIZING/HEALTHY/DEGRADED/RECOVERING/FAILED/DISABLED), never treating
// stale readings as current, recovery budget accounting, SCD40-specific
// observation classification outside the common monitor, and SensorHealthV1
// payload shape/publication cadence.

namespace {

class SensorSpyMqtt final : public IMqttClient {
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

SensorHealthMonitor::Config testConfig() {
    SensorHealthMonitor::Config config;
    config.degradedThreshold = 3;
    config.recoveryBudget = 2;
    return config;
}

}  // namespace

// ---------- state machine ----------

void shouldStartInInitializing() {
    SensorHealthMonitor monitor(testConfig());
    TEST_ASSERT_EQUAL_STRING("INITIALIZING", monitor.stateName());
}

void shouldBecomeHealthyOnFirstValidObservation() {
    SensorHealthMonitor monitor(testConfig());
    monitor.observe(true, nullptr, 5000);
    TEST_ASSERT_EQUAL_STRING("HEALTHY", monitor.stateName());
    TEST_ASSERT_EQUAL_UINT32(5000, monitor.lastValidUptimeMs());
    TEST_ASSERT_EQUAL_UINT32(0, monitor.consecutiveErrors());
}

void shouldStayHealthyBelowErrorThreshold() {
    SensorHealthMonitor monitor(testConfig());
    monitor.observe(true, nullptr, 1000);
    monitor.observe(false, "crc_mismatch", 2000);
    monitor.observe(false, "crc_mismatch", 3000);
    TEST_ASSERT_EQUAL_STRING("HEALTHY", monitor.stateName());
    TEST_ASSERT_EQUAL_UINT32(2, monitor.consecutiveErrors());
}

void shouldDegradeAtErrorThresholdAndKeepLastValidUptime() {
    SensorHealthMonitor monitor(testConfig());
    monitor.observe(true, nullptr, 1000);
    monitor.observe(false, "i2c_read_failed", 2000);
    monitor.observe(false, "i2c_read_failed", 3000);
    monitor.observe(false, "i2c_read_failed", 4000);
    TEST_ASSERT_EQUAL_STRING("DEGRADED", monitor.stateName());
    // The last valid reading stays visibly historical — never refreshed by errors.
    TEST_ASSERT_EQUAL_UINT32(1000, monitor.lastValidUptimeMs());
    TEST_ASSERT_EQUAL_STRING("i2c_read_failed", monitor.lastErrorCode());
}

void shouldRecoverToHealthyOnValidAfterDegraded() {
    SensorHealthMonitor monitor(testConfig());
    monitor.observe(true, nullptr, 1000);
    for (int i = 0; i < 3; ++i) monitor.observe(false, "x", 2000 + i);
    TEST_ASSERT_EQUAL_STRING("DEGRADED", monitor.stateName());
    monitor.observe(true, nullptr, 9000);
    TEST_ASSERT_EQUAL_STRING("HEALTHY", monitor.stateName());
    TEST_ASSERT_EQUAL_UINT32(0, monitor.consecutiveErrors());
    TEST_ASSERT_EQUAL_UINT32(9000, monitor.lastValidUptimeMs());
}

void shouldDegradeFromInitializingWhenSensorNeverWorked() {
    SensorHealthMonitor monitor(testConfig());
    for (int i = 0; i < 3; ++i) monitor.observe(false, "no_i2c_ack", 1000 + i);
    TEST_ASSERT_EQUAL_STRING("DEGRADED", monitor.stateName());
    // Never had a valid reading: uptime marker stays zero, never invented.
    TEST_ASSERT_EQUAL_UINT32(0, monitor.lastValidUptimeMs());
}

void shouldEnterRecoveringOnAdapterRecoveryAttempt() {
    SensorHealthMonitor monitor(testConfig());
    monitor.observe(true, nullptr, 1000);
    for (int i = 0; i < 3; ++i) monitor.observe(false, "x", 2000 + i);
    monitor.noteRecoveryAttempt(5000);
    TEST_ASSERT_EQUAL_STRING("RECOVERING", monitor.stateName());
    TEST_ASSERT_EQUAL_UINT32(1, monitor.recoveryAttempts());
}

void shouldFailAfterRecoveryBudgetExhausted() {
    SensorHealthMonitor monitor(testConfig());  // budget 2
    monitor.observe(true, nullptr, 1000);
    for (int i = 0; i < 3; ++i) monitor.observe(false, "x", 2000 + i);
    monitor.noteRecoveryAttempt(5000);
    monitor.observe(false, "x", 6000);  // recovery did not help
    monitor.noteRecoveryAttempt(7000);
    monitor.observe(false, "x", 8000);
    TEST_ASSERT_EQUAL_STRING("FAILED", monitor.stateName());
}

void shouldSelfHealFromFailedOnValidObservation() {
    SensorHealthMonitor monitor(testConfig());
    monitor.observe(true, nullptr, 1000);
    for (int i = 0; i < 3; ++i) monitor.observe(false, "x", 2000 + i);
    monitor.noteRecoveryAttempt(5000);
    monitor.observe(false, "x", 6000);
    monitor.noteRecoveryAttempt(7000);
    monitor.observe(false, "x", 8000);
    TEST_ASSERT_EQUAL_STRING("FAILED", monitor.stateName());
    monitor.observe(true, nullptr, 20000);
    TEST_ASSERT_EQUAL_STRING("HEALTHY", monitor.stateName());
    TEST_ASSERT_EQUAL_UINT32(0, monitor.recoveryAttempts());  // budget resets on health
}

void shouldStayDisabledRegardlessOfObservations() {
    SensorHealthMonitor monitor(testConfig());
    monitor.disable();
    monitor.observe(true, nullptr, 1000);
    monitor.observe(false, "x", 2000);
    TEST_ASSERT_EQUAL_STRING("DISABLED", monitor.stateName());
}

// ---------- SCD40 observation classifier (adapter-specific, outside monitor) ----------

void shouldTreatWarmupDataNotReadyAsNeutral() {
    // SCD40 needs ~5 s for the first measurement after start: data_not_ready
    // inside the warmup window is not an error observation at all.
    TEST_ASSERT_EQUAL(sensors::ObservationKind::Neutral,
                      sensors::classifyScd40Read(false, "data_not_ready", 3000, 5000));
}

void shouldTreatPostWarmupDataNotReadyAsError() {
    TEST_ASSERT_EQUAL(sensors::ObservationKind::Error,
                      sensors::classifyScd40Read(false, "data_not_ready", 20000, 5000));
}

void shouldTreatValidReadAsValid() {
    TEST_ASSERT_EQUAL(sensors::ObservationKind::Valid,
                      sensors::classifyScd40Read(true, nullptr, 1000, 5000));
}

void shouldTreatIdleRestartAsRecoveryAttempt() {
    TEST_ASSERT_EQUAL(sensors::ObservationKind::RecoveryAttempt,
                      sensors::classifyScd40Read(false, "sensor_was_idle_restarted", 20000, 5000));
}

// ---------- SensorHealthV1 reporter ----------

void shouldPublishSensorHealthOnStateChange() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0x1234u, 0x5678u);
    SensorSpyMqtt mqtt;
    SensorHealthMonitor monitor(testConfig());
    sensors::SensorHealthReporter reporter(device, firmware, boot, "scd40");

    monitor.observe(true, nullptr, 1000);  // -> HEALTHY (change)
    reporter.loop(10000, mqtt, monitor, 0);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/diagnostics/sensors", mqtt.lastTopic.c_str());

    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, mqtt.lastPayload));
    TEST_ASSERT_EQUAL_STRING("2.0", doc["schemaVersion"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("scd40", doc["sensorId"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("HEALTHY", doc["state"].as<const char*>());
    TEST_ASSERT_EQUAL_UINT32(0, doc["consecutiveErrors"].as<uint32_t>());
    TEST_ASSERT_EQUAL_UINT32(1000, doc["lastValidUptimeMs"].as<uint32_t>());
    TEST_ASSERT_LESS_OR_EQUAL(512, mqtt.lastPayload.size());
}

void shouldNotRepublishUnchangedStateBeforeSummaryWindow() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(1u, 1u);
    SensorSpyMqtt mqtt;
    SensorHealthMonitor monitor(testConfig());
    sensors::SensorHealthReporter reporter(device, firmware, boot, "scd40");

    monitor.observe(true, nullptr, 1000);
    reporter.loop(10000, mqtt, monitor, 0);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);
    reporter.loop(20000, mqtt, monitor, 0);
    reporter.loop(30000, mqtt, monitor, 0);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);  // unchanged: no spam
}

void shouldPublishSummaryAtSixtySecondsEvenUnchanged() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(1u, 1u);
    SensorSpyMqtt mqtt;
    SensorHealthMonitor monitor(testConfig());
    sensors::SensorHealthReporter reporter(device, firmware, boot, "scd40");

    monitor.observe(true, nullptr, 1000);
    reporter.loop(10000, mqtt, monitor, 0);
    TEST_ASSERT_EQUAL(1, mqtt.publishCalls);
    reporter.loop(70001, mqtt, monitor, 0);
    TEST_ASSERT_EQUAL(2, mqtt.publishCalls);  // 60 s summary
}

void shouldIncludeCountersAndErrorCodeWhenDegraded() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(1u, 1u);
    SensorSpyMqtt mqtt;
    SensorHealthMonitor monitor(testConfig());
    sensors::SensorHealthReporter reporter(device, firmware, boot, "scd40");

    monitor.observe(true, nullptr, 1000);
    for (int i = 0; i < 3; ++i) monitor.observe(false, "crc_mismatch", 2000 + i);
    reporter.loop(10000, mqtt, monitor, 2);  // restartCount passthrough from adapter

    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, mqtt.lastPayload));
    TEST_ASSERT_EQUAL_STRING("DEGRADED", doc["state"].as<const char*>());
    TEST_ASSERT_EQUAL_UINT32(3, doc["consecutiveErrors"].as<uint32_t>());
    TEST_ASSERT_EQUAL_UINT32(2, doc["restartCount"].as<uint32_t>());
    TEST_ASSERT_EQUAL_STRING("crc_mismatch", doc["lastErrorCode"].as<const char*>());
    TEST_ASSERT_EQUAL_UINT32(1000, doc["lastValidUptimeMs"].as<uint32_t>());
}

// --- T8 follow-up: post-restart measurement window suppression ---

void shouldSuppressDataNotReadyWithinPostRestartWindow() {
    // after a successful idle-restart the first measurement can only exist
    // ~5 s later; data_not_ready inside that window is expected, not error
    TEST_ASSERT_EQUAL_INT(static_cast<int>(sensors::ObservationKind::Neutral),
        static_cast<int>(sensors::classifyScd40Read(false, "data_not_ready", 100000, 12000, 100000 - 3000 + 6000)));
}

void shouldNotSuppressDataNotReadyAfterPostRestartWindowExpires() {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(sensors::ObservationKind::Error),
        static_cast<int>(sensors::classifyScd40Read(false, "data_not_ready", 100000, 12000, 100000 - 7000 + 6000)));
}

void shouldNotSuppressDataNotReadyWithoutAnyRestartAfterBootWarmup() {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(sensors::ObservationKind::Error),
        static_cast<int>(sensors::classifyScd40Read(false, "data_not_ready", 100000, 12000, 0)));
}

void shouldKeepValidReadingsValidInsidePostRestartWindow() {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(sensors::ObservationKind::Valid),
        static_cast<int>(sensors::classifyScd40Read(true, nullptr, 100000, 12000, 100000)));
}

void shouldNotSuppressFailedRestartAsWindow() {
    // a FAILED restart does not start a measurement window: the sensor was
    // never actually restarted, so data_not_ready remains real evidence
    TEST_ASSERT_EQUAL_INT(static_cast<int>(sensors::ObservationKind::Error),
        static_cast<int>(sensors::classifyScd40Read(false, "sensor_was_idle_restart_failed", 100000, 12000, 0)));
}
