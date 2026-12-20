#include <unity.h>

#include "IndicatorState.h"
#include "LedPattern.h"

void shouldKeepLedOffInOffMode() {
    for (unsigned long t = 0; t < 5000; t += 37) {
        TEST_ASSERT_FALSE(ledPatternIsOn(LedPatternMode::Off, t));
    }
}

void shouldKeepLedOnInOnMode() {
    for (unsigned long t = 0; t < 5000; t += 37) {
        TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::On, t));
    }
}

void shouldBlinkSlowlyWithHalfDutyCycle() {
    TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::SlowBlink, 0));
    TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::SlowBlink, 499));
    TEST_ASSERT_FALSE(ledPatternIsOn(LedPatternMode::SlowBlink, 500));
    TEST_ASSERT_FALSE(ledPatternIsOn(LedPatternMode::SlowBlink, 999));
    TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::SlowBlink, 1000));
}

void shouldBlinkIntermittentlyFasterThanSlowBlink() {
    TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::IntermittentBlink, 0));
    TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::IntermittentBlink, 124));
    TEST_ASSERT_FALSE(ledPatternIsOn(LedPatternMode::IntermittentBlink, 125));
    TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::IntermittentBlink, 250));
    TEST_ASSERT_TRUE(LED_INTERMITTENT_BLINK_PERIOD_MS < LED_SLOW_BLINK_PERIOD_MS);
}

void shouldPulseSoftlyWithShortOffDips() {
    // SoftPulse: mostly on, with off dips of LED_SOFT_PULSE_OFF_MS per period.
    TEST_ASSERT_FALSE(ledPatternIsOn(LedPatternMode::SoftPulse, 0));
    TEST_ASSERT_FALSE(ledPatternIsOn(LedPatternMode::SoftPulse, LED_SOFT_PULSE_OFF_MS - 1));
    TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::SoftPulse, LED_SOFT_PULSE_OFF_MS));
    TEST_ASSERT_TRUE(ledPatternIsOn(LedPatternMode::SoftPulse, 900));
}

void shouldTurnGreenOffOnCriticalFault() {
    IndicatorInputs in;
    in.criticalFault = true;
    in.mqttConnected = true;
    in.wifiConnected = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::Off, modes.green);
    TEST_ASSERT_EQUAL(LedPatternMode::On, modes.red);
}

void shouldBlinkGreenSlowlyWhileBooting() {
    IndicatorInputs in;
    in.booting = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::SlowBlink, modes.green);
}

void shouldBlinkGreenIntermittentlyWhenMqttUnavailable() {
    IndicatorInputs in;
    in.booting = false;
    in.wifiConnected = true;
    in.mqttConnected = false;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::IntermittentBlink, modes.green);
}

void shouldKeepGreenOnWhenOperational() {
    IndicatorInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::On, modes.green);
    TEST_ASSERT_EQUAL(LedPatternMode::Off, modes.red);
}

void shouldPulseGreenSoftlyDuringAudioPlayback() {
    IndicatorInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.audioPlaying = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::SoftPulse, modes.green);
}

void shouldPrioritizeBootOverAudioPlayback() {
    IndicatorInputs in;
    in.booting = true;
    in.audioPlaying = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::SlowBlink, modes.green);
}

void shouldBlinkRedSlowlyOnSensorFault() {
    IndicatorInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.sensorFault = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::SlowBlink, modes.red);
}

void shouldBlinkRedIntermittentlyOnProlongedConnectivityFault() {
    IndicatorInputs in;
    in.connectivityFaultProlonged = true;
    in.sensorFault = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::IntermittentBlink, modes.red);
}

void shouldPrioritizeCriticalFaultOverOtherRedStates() {
    IndicatorInputs in;
    in.criticalFault = true;
    in.connectivityFaultProlonged = true;
    in.sensorFault = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::On, modes.red);
}

void shouldKeepRedOffInNormalOperation() {
    IndicatorInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    const IndicatorModes modes = resolveIndicatorModes(in);
    TEST_ASSERT_EQUAL(LedPatternMode::Off, modes.red);
}
