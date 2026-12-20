#include <unity.h>

#include <stdint.h>
#include <string.h>

#include "AppConfig.h"
#include "DigitalLineProbe.h"
#include "SoundLevelStats.h"

// ---- Linha digital (PIR opcional no GPIO 27, RCWL-0516 no GPIO 32) ----

void shouldClassifyLineAsFloatingWhenLevelFollowsInternalPull() {
    // Sem sensor: pull-up le HIGH e pull-down le LOW.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DigitalLineState::Floating),
        static_cast<int>(classifyDigitalLine(true, false)));
}

void shouldClassifyLineAsDrivenLowWhenSensorHoldsLowAgainstPullUp() {
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DigitalLineState::DrivenLow),
        static_cast<int>(classifyDigitalLine(false, false)));
}

void shouldClassifyLineAsDrivenHighWhenSensorHoldsHighAgainstPullDown() {
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DigitalLineState::DrivenHigh),
        static_cast<int>(classifyDigitalLine(true, true)));
}

void shouldClassifyLineAsInconsistentWhenLevelOpposesBothPulls() {
    // Pull-up le LOW e pull-down le HIGH: o sinal mudou entre as amostras.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DigitalLineState::Inconsistent),
        static_cast<int>(classifyDigitalLine(false, true)));
}

void shouldNotReportPresenceFromFloatingLine() {
    PresenceReading reading = presenceFromLineState(DigitalLineState::Floating);
    TEST_ASSERT_FALSE(reading.isValid);
    TEST_ASSERT_FALSE(reading.presenceDetected);
}

void shouldNotReportPresenceFromInconsistentLine() {
    PresenceReading reading = presenceFromLineState(DigitalLineState::Inconsistent);
    TEST_ASSERT_FALSE(reading.isValid);
}

void shouldReportNoPresenceFromDrivenLowLine() {
    PresenceReading reading = presenceFromLineState(DigitalLineState::DrivenLow);
    TEST_ASSERT_TRUE(reading.isValid);
    TEST_ASSERT_FALSE(reading.presenceDetected);
}

void shouldReportPresenceFromDrivenHighLine() {
    PresenceReading reading = presenceFromLineState(DigitalLineState::DrivenHigh);
    TEST_ASSERT_TRUE(reading.isValid);
    TEST_ASSERT_TRUE(reading.presenceDetected);
}

void shouldNameDigitalLineStatesForSerialLogs() {
    TEST_ASSERT_EQUAL_STRING("floating", digitalLineStateToString(DigitalLineState::Floating));
    TEST_ASSERT_EQUAL_STRING("driven_low", digitalLineStateToString(DigitalLineState::DrivenLow));
    TEST_ASSERT_EQUAL_STRING("driven_high", digitalLineStateToString(DigitalLineState::DrivenHigh));
    TEST_ASSERT_EQUAL_STRING("inconsistent", digitalLineStateToString(DigitalLineState::Inconsistent));
}

// ---- Sensor de som (GPIO 34, ADC1) ----

void shouldComputeSoundStatsFromSamples() {
    const uint16_t samples[] = {2000, 2100, 1900, 2050, 1950};
    SoundLevelStats stats = computeSoundLevelStats(samples, 5);
    TEST_ASSERT_TRUE(stats.isValid);
    TEST_ASSERT_EQUAL_UINT16(1900, stats.rawMin);
    TEST_ASSERT_EQUAL_UINT16(2100, stats.rawMax);
    TEST_ASSERT_EQUAL_UINT16(2000, stats.rawAverage);
    TEST_ASSERT_EQUAL_UINT16(200, stats.peakToPeak);
}

void shouldRejectSoundStatsWithoutSamples() {
    SoundLevelStats stats = computeSoundLevelStats(nullptr, 0);
    TEST_ASSERT_FALSE(stats.isValid);
}

void shouldNotOverflowSoundAverageAtFullScale() {
    uint16_t samples[64];
    for (int i = 0; i < 64; ++i) {
        samples[i] = 4095;
    }
    SoundLevelStats stats = computeSoundLevelStats(samples, 64);
    TEST_ASSERT_EQUAL_UINT16(4095, stats.rawAverage);
    TEST_ASSERT_EQUAL_UINT16(0, stats.peakToPeak);
}

// ---- Mapa de hardware ----

void shouldMatchDocumentedHardwareMap() {
    TEST_ASSERT_EQUAL_INT(2, HEARTBEAT_LED_PIN);
    TEST_ASSERT_EQUAL_INT(4, DHT_PIN);
    TEST_ASSERT_EQUAL_INT(21, I2C_SDA_PIN);
    TEST_ASSERT_EQUAL_INT(22, I2C_SCL_PIN);
    TEST_ASSERT_EQUAL_INT(25, AUDIO_I2S_LRC_PIN);
    TEST_ASSERT_EQUAL_INT(26, AUDIO_I2S_BCLK_PIN);
    TEST_ASSERT_EQUAL_INT(27, PRESENCE_SENSOR_PIN);
    TEST_ASSERT_EQUAL_INT(32, RADAR_MOTION_SENSOR_PIN);
    TEST_ASSERT_EQUAL_INT(33, AUDIO_I2S_DIN_PIN);
    TEST_ASSERT_EQUAL_INT(34, SOUND_SENSOR_PIN);
    TEST_ASSERT_EQUAL_HEX8(0x23, BH1750_I2C_ADDRESS);
}

void shouldNotDeclarePresenceSensorWithoutInstalledHardware() {
    // O dono nao possui AM312: GPIO 27 fica reservado e nada de presenca vai para o payload.
    TEST_ASSERT_FALSE_MESSAGE(PRESENCE_SENSOR_INSTALLED, "PRESENCE_SENSOR_INSTALLED must stay false until a PIR is wired to GPIO 27");
}

void shouldNotSampleSoundSensorWithoutInstalledHardware() {
    // O dono nao possui sensor de som: GPIO 34 fica reservado e nao e amostrado.
    TEST_ASSERT_FALSE_MESSAGE(SOUND_SENSOR_INSTALLED, "SOUND_SENSOR_INSTALLED must stay false until a sound sensor is wired to GPIO 34");
}

void shouldOnlyProbeDigitalMotionLinesOnPinsWithInternalPulls() {
    // GPIO 34-39 nao tem pull-up/pull-down interno: a deteccao de linha solta nao funcionaria.
    TEST_ASSERT_TRUE_MESSAGE(PRESENCE_SENSOR_PIN < 34, "PRESENCE_SENSOR_PIN needs internal pulls");
    TEST_ASSERT_TRUE_MESSAGE(RADAR_MOTION_SENSOR_PIN < 34, "RADAR_MOTION_SENSOR_PIN needs internal pulls");
}
