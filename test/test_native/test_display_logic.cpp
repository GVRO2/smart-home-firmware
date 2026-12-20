#include <unity.h>

#include <string>

#include "DisplayStateMachine.h"
#include "FaceAnimation.h"
#include "ScreenContent.h"

// ---------- Display rotation ----------

void shouldShowBootScreenWhileBooting() {
    DisplayTimingConfig cfg;
    DisplayRotation rot;
    DisplayInputs in;
    in.booting = true;
    in.wifiConnected = true;
    TEST_ASSERT_EQUAL(DisplayScreen::Boot, resolveDisplayScreen(in, cfg, rot, 1000));
    TEST_ASSERT_EQUAL(DisplayScreen::Boot, resolveDisplayScreen(in, cfg, rot, 999999));
}

void shouldStartRotationOnFaceScreen() {
    DisplayTimingConfig cfg;
    DisplayRotation rot;
    DisplayInputs in;
    in.wifiConnected = true;
    TEST_ASSERT_EQUAL(DisplayScreen::Face, resolveDisplayScreen(in, cfg, rot, 0));
}

void shouldRotateFromFaceToEnvironmentAfterDwell() {
    DisplayTimingConfig cfg;
    cfg.faceMs = 15000;
    DisplayRotation rot;
    DisplayInputs in;
    in.wifiConnected = true;
    TEST_ASSERT_EQUAL(DisplayScreen::Face, resolveDisplayScreen(in, cfg, rot, 0));
    TEST_ASSERT_EQUAL(DisplayScreen::Face, resolveDisplayScreen(in, cfg, rot, 14999));
    TEST_ASSERT_EQUAL(DisplayScreen::Environment, resolveDisplayScreen(in, cfg, rot, 15000));
}

void shouldRotateThroughAllScreensInOrder() {
    DisplayTimingConfig cfg;
    DisplayRotation rot;
    DisplayInputs in;
    in.wifiConnected = true;
    DisplayScreen first = resolveDisplayScreen(in, cfg, rot, 0);
    TEST_ASSERT_EQUAL(DisplayScreen::Face, first);
    TEST_ASSERT_EQUAL(DisplayScreen::Environment, resolveDisplayScreen(in, cfg, rot, cfg.faceMs));
    TEST_ASSERT_EQUAL(DisplayScreen::Diagnostics, resolveDisplayScreen(in, cfg, rot, cfg.faceMs + cfg.environmentMs));
    TEST_ASSERT_EQUAL(DisplayScreen::Face, resolveDisplayScreen(in, cfg, rot, cfg.faceMs + cfg.environmentMs + cfg.diagnosticsMs));
}

void shouldGiveAlertPriorityOverRotation() {
    DisplayTimingConfig cfg;
    DisplayRotation rot;
    DisplayInputs in;
    in.wifiConnected = true;
    resolveDisplayScreen(in, cfg, rot, 0);
    in.hasAlert = true;
    TEST_ASSERT_EQUAL(DisplayScreen::Alert, resolveDisplayScreen(in, cfg, rot, 5000));
}

void shouldShowOfflineScreenWhenWifiDrops() {
    DisplayTimingConfig cfg;
    DisplayRotation rot;
    DisplayInputs in;
    in.wifiConnected = true;
    resolveDisplayScreen(in, cfg, rot, 0);
    in.wifiConnected = false;
    TEST_ASSERT_EQUAL(DisplayScreen::Offline, resolveDisplayScreen(in, cfg, rot, 5000));
}

void shouldPreferAlertOverOffline() {
    DisplayTimingConfig cfg;
    DisplayRotation rot;
    DisplayInputs in;
    in.wifiConnected = false;
    in.hasAlert = true;
    TEST_ASSERT_EQUAL(DisplayScreen::Alert, resolveDisplayScreen(in, cfg, rot, 5000));
}

void shouldResumeRotationWithoutInstantFlipAfterOverride() {
    DisplayTimingConfig cfg;
    DisplayRotation rot;
    DisplayInputs in;
    in.wifiConnected = true;
    resolveDisplayScreen(in, cfg, rot, 0);
    in.hasAlert = true;
    resolveDisplayScreen(in, cfg, rot, 2000);
    in.hasAlert = false;
    const DisplayScreen resumed = resolveDisplayScreen(in, cfg, rot, 5000);
    TEST_ASSERT_EQUAL(DisplayScreen::Face, resumed);
    // Rotation dwell restarts after override: still Face 1s before the full dwell.
    TEST_ASSERT_EQUAL(DisplayScreen::Face, resolveDisplayScreen(in, cfg, rot, 5000 + cfg.faceMs - 1));
    TEST_ASSERT_EQUAL(DisplayScreen::Environment, resolveDisplayScreen(in, cfg, rot, 5000 + cfg.faceMs));
}

// ---------- Face expressions ----------

void shouldResolveAvailableExpressionWhenOperational() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    TEST_ASSERT_EQUAL(FaceExpression::Available, resolveFaceExpression(in));
}

void shouldResolveDisconnectedExpressionWhenMqttDown() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = false;
    TEST_ASSERT_EQUAL(FaceExpression::Disconnected, resolveFaceExpression(in));
}

void shouldResolvePlayingAudioExpression() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.audioPlaying = true;
    TEST_ASSERT_EQUAL(FaceExpression::PlayingAudio, resolveFaceExpression(in));
}

void shouldResolveAttentionExpressionFromRealMotion() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.motionRecentlyDetected = true;
    TEST_ASSERT_EQUAL(FaceExpression::Attention, resolveFaceExpression(in));
}

void shouldResolveFaultExpression() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.faultActive = true;
    TEST_ASSERT_EQUAL(FaceExpression::Fault, resolveFaceExpression(in));
}

void shouldBlinkNaturally() {
    // Eyes must be open most of the time but close within every blink window.
    bool sawClosed = false;
    bool sawOpen = false;
    for (unsigned long t = 0; t < FACE_BLINK_PERIOD_MS * 2; t += 20) {
        if (faceEyesOpenAt(t)) sawOpen = true; else sawClosed = true;
    }
    TEST_ASSERT_TRUE(sawOpen);
    TEST_ASSERT_TRUE(sawClosed);
}

void shouldAnimateMouthOnlyWhilePlayingAudio() {
    FaceFrame idle = computeFaceFrame(FaceExpression::Available, 1000);
    TEST_ASSERT_EQUAL(0, idle.mouthOpen);
    bool sawOpenMouth = false;
    for (unsigned long t = 0; t < 2000; t += 100) {
        if (computeFaceFrame(FaceExpression::PlayingAudio, t).mouthOpen > 1) sawOpenMouth = true;
    }
    TEST_ASSERT_TRUE(sawOpenMouth);
}

void shouldNeverBlinkDuringAttention() {
    for (unsigned long t = 0; t < 10000; t += 137) {
        TEST_ASSERT_TRUE(computeFaceFrame(FaceExpression::Attention, t).eyesOpen);
    }
}

// ---------- Environment screen formatting ----------

void shouldFormatRealMeasurements() {
    NodeStatus status;
    status.hasTemperature = true;
    status.temperatureCelsius = 26.4f;
    status.hasHumidity = true;
    status.humidityPercentage = 58.0f;
    status.hasCo2 = true;
    status.co2Ppm = 820;
    status.hasLux = true;
    status.luminosityLux = 124.0f;
    status.radarStateKnown = true;
    status.radarMotionDetected = true;
    TEST_ASSERT_EQUAL_STRING("TEMP: 26.4 C", formatTempLine(status).c_str());
    TEST_ASSERT_EQUAL_STRING("UMID: 58 %", formatHumLine(status).c_str());
    TEST_ASSERT_EQUAL_STRING("CO2:  820 ppm", formatCo2Line(status).c_str());
    TEST_ASSERT_EQUAL_STRING("LUZ:  124 lx", formatLuxLine(status).c_str());
    TEST_ASSERT_EQUAL_STRING("RADAR: MOVIMENTO", formatRadarLine(status).c_str());
}

void shouldShowUnavailableMarkerWhenReadingsMissing() {
    NodeStatus status;  // nothing valid
    TEST_ASSERT_EQUAL_STRING("TEMP: N/D", formatTempLine(status).c_str());
    TEST_ASSERT_EQUAL_STRING("UMID: N/D", formatHumLine(status).c_str());
    TEST_ASSERT_EQUAL_STRING("CO2:  N/D", formatCo2Line(status).c_str());
    TEST_ASSERT_EQUAL_STRING("LUZ:  N/D", formatLuxLine(status).c_str());
    TEST_ASSERT_EQUAL_STRING("RADAR: N/D", formatRadarLine(status).c_str());
}

void shouldShowRadarIdleWhenNoMotion() {
    NodeStatus status;
    status.radarStateKnown = true;
    status.radarMotionDetected = false;
    TEST_ASSERT_EQUAL_STRING("RADAR: PARADO", formatRadarLine(status).c_str());
}

// ---------- Diagnostics ----------

void shouldMapDiagnosticStatesToShortLabels() {
    TEST_ASSERT_EQUAL_STRING("OK", diagStateLabel(DiagState::Ok));
    TEST_ASSERT_EQUAL_STRING("DESC", diagStateLabel(DiagState::Disconnected));
    TEST_ASSERT_EQUAL_STRING("INDISP", diagStateLabel(DiagState::Unavailable));
    TEST_ASSERT_EQUAL_STRING("DESAB", diagStateLabel(DiagState::Disabled));
    TEST_ASSERT_EQUAL_STRING("N/VAL", diagStateLabel(DiagState::NotValidated));
}

void shouldBuildDiagnosticsLines() {
    TEST_ASSERT_EQUAL_STRING("WIFI OK", diagLine("WIFI", DiagState::Ok).c_str());
    TEST_ASSERT_EQUAL_STRING("MQTT DESC", diagLine("MQTT", DiagState::Disconnected).c_str());
}

// ---------- Alerts ----------

void shouldNotAlertWhileBooting() {
    NodeStatus status;
    status.booting = true;
    TEST_ASSERT_EQUAL(0, evaluateAlerts(status, 1000, 30.0f).count);
    TEST_ASSERT_FALSE(hasActiveAlert(status, 1000, 30.0f));
}

void shouldAlertOnWifiLoss() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = false;
    const AlertList alerts = evaluateAlerts(status, 1000, 30.0f);
    TEST_ASSERT_TRUE(alerts.count >= 1);
    TEST_ASSERT_EQUAL_STRING("WIFI DESCONECTADO", alerts.items[0].c_str());
}

void shouldAlertOnMqttLossOnlyWhenWifiUp() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = true;
    status.mqttConnected = false;
    const AlertList alerts = evaluateAlerts(status, 1000, 30.0f);
    bool foundMqtt = false;
    for (int i = 0; i < alerts.count; i++) {
        if (alerts.items[i] == "MQTT DESCONECTADO") foundMqtt = true;
    }
    TEST_ASSERT_TRUE(foundMqtt);
}

void shouldAlertOnSensorFailures() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = true;
    status.mqttConnected = true;
    status.dhtOk = false;
    status.lightSensorOk = false;
    status.co2SensorOk = false;
    const AlertList alerts = evaluateAlerts(status, 1000, 30.0f);
    TEST_ASSERT_EQUAL(3, alerts.count);
}

void shouldNotAlertWhenEverythingHealthy() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = true;
    status.mqttConnected = true;
    status.dhtOk = true;
    status.lightSensorOk = true;
    status.co2SensorOk = true;
    TEST_ASSERT_EQUAL(0, evaluateAlerts(status, 1000, 30.0f).count);
}

void shouldCapAlertListAtMaximum() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = false;
    status.dhtOk = false;
    status.lightSensorOk = false;
    status.co2SensorOk = false;
    TEST_ASSERT_TRUE(evaluateAlerts(status, 1000, 30.0f).count <= AlertList::MAX_ALERTS);
}

void shouldAlertWhenCo2ExceedsThreshold() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = true;
    status.mqttConnected = true;
    status.dhtOk = true;
    status.lightSensorOk = true;
    status.co2SensorOk = true;
    status.hasCo2 = true;
    status.co2Ppm = 1001;
    const AlertList alerts = evaluateAlerts(status, 1000, 30.0f);
    TEST_ASSERT_EQUAL(1, alerts.count);
    TEST_ASSERT_EQUAL_STRING("CO2 ELEVADO", alerts.items[0].c_str());
}

void shouldNotAlertWhenCo2AtThreshold() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = true;
    status.mqttConnected = true;
    status.dhtOk = true;
    status.lightSensorOk = true;
    status.co2SensorOk = true;
    status.hasCo2 = true;
    status.co2Ppm = 1000;
    TEST_ASSERT_EQUAL(0, evaluateAlerts(status, 1000, 30.0f).count);
}

void shouldAlertWhenTemperatureExceedsThreshold() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = true;
    status.mqttConnected = true;
    status.dhtOk = true;
    status.lightSensorOk = true;
    status.co2SensorOk = true;
    status.hasTemperature = true;
    status.temperatureCelsius = 30.1f;
    const AlertList alerts = evaluateAlerts(status, 1000, 30.0f);
    TEST_ASSERT_EQUAL(1, alerts.count);
    TEST_ASSERT_EQUAL_STRING("TEMPERATURA ELEVADA", alerts.items[0].c_str());
}

void shouldNotInventEnvironmentalDataWhenReadingsMissing() {
    NodeStatus status;
    status.booting = false;
    status.wifiConnected = true;
    status.mqttConnected = true;
    status.dhtOk = true;
    status.lightSensorOk = true;
    status.co2SensorOk = true;
    TEST_ASSERT_EQUAL(0, evaluateAlerts(status, 1000, 30.0f).count);
}

void shouldResolveRestingExpressionAfterExtendedInactivity() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.extendedInactivity = true;
    TEST_ASSERT_EQUAL(FaceExpression::Resting, resolveFaceExpression(in));
}

void shouldPreferAttentionOverResting() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.motionRecentlyDetected = true;
    in.extendedInactivity = true;
    TEST_ASSERT_EQUAL(FaceExpression::Attention, resolveFaceExpression(in));
}

void shouldKeepRestingEyesClosed() {
    const FaceFrame frame = computeFaceFrame(FaceExpression::Resting, 5000);
    TEST_ASSERT_FALSE(frame.eyesOpen);
}
