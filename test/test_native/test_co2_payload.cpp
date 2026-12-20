#include <unity.h>

#include <ArduinoJson.h>

#include <string>

#include "Co2Reading.h"
#include "MqttMessageBuilder.h"

void shouldIncludeCo2PpmAsIntegerWhenReadingHasCo2() {
    EnvironmentReading reading;
    reading.co2Ppm = 612;
    reading.hasCo2 = true;

    std::string payload = buildEnvironmentPayloadJson(reading, "bedroom", "esp32-bedroom-01", "2026-12-19T20:30:00Z");

    JsonDocument document;
    TEST_ASSERT_EQUAL(DeserializationError::Ok, deserializeJson(document, payload.c_str()).code());
    TEST_ASSERT_TRUE(document["co2Ppm"].is<int>());
    TEST_ASSERT_EQUAL_INT(612, document["co2Ppm"].as<int>());
}

void shouldOmitCo2PpmWhenReadingHasNoCo2() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 24.1f;
    reading.hasTemperature = true;

    std::string payload = buildEnvironmentPayloadJson(reading, "bedroom", "esp32-bedroom-01", "2026-12-19T20:30:00Z");

    JsonDocument document;
    deserializeJson(document, payload.c_str());
    TEST_ASSERT_TRUE(document["co2Ppm"].isNull());
}

void shouldTreatCo2AsValidSensorValue() {
    EnvironmentReading reading;
    reading.co2Ppm = 430;
    reading.hasCo2 = true;

    TEST_ASSERT_TRUE(reading.hasAnyValidValue());
}

void shouldApplyOnlyValidScd4xMeasurementToReading() {
    Scd4xMeasurement valid;
    valid.isValid = true;
    valid.co2Ppm = 612;
    valid.reason = "ok";

    EnvironmentReading reading;
    applyCo2Measurement(reading, valid);
    TEST_ASSERT_TRUE(reading.hasCo2);
    TEST_ASSERT_EQUAL_UINT16(612, reading.co2Ppm);

    Scd4xMeasurement invalid;
    invalid.reason = "data_not_ready";
    EnvironmentReading untouched;
    applyCo2Measurement(untouched, invalid);
    TEST_ASSERT_FALSE(untouched.hasCo2);
    TEST_ASSERT_FALSE(untouched.hasAnyValidValue());
}

void shouldRejectCo2AboveBackendContractRange() {
    // Contrato do backend (ADR-019 do smart-home): 0 a 40000 ppm.
    Scd4xMeasurement outOfRange;
    outOfRange.isValid = true;
    outOfRange.co2Ppm = 40001;

    EnvironmentReading reading;
    applyCo2Measurement(reading, outOfRange);
    TEST_ASSERT_FALSE(reading.hasCo2);
}
