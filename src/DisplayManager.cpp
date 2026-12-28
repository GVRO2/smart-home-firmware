#include "DisplayManager.h"

#include <cstring>

#ifdef ARDUINO

#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>

#include "FaceAnimation.h"
#include "ScreenContent.h"

// Controller selection: the NFP1315-157B panel family is driven by an SSD1315
// (U8g2 has a native driver for it; the SSD1315 is also command-compatible
// with the SSD1306). If physical validation shows horizontally shifted
// columns, the panel is actually an SH1106 — flip OLED_CONTROLLER_SH1106 in
// AppConfig.h (single point of change).
static U8G2_SSD1315_128X64_NONAME_F_HW_I2C u8g2Ssd1306(U8G2_R0, U8X8_PIN_NONE);
static U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2Sh1106(U8G2_R0, U8X8_PIN_NONE);

namespace {

constexpr int SCREEN_WIDTH = 128;
constexpr int LINE_HEIGHT = 10;

uint32_t fnv1aHash(const uint8_t* data, size_t len) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < len; i++) {
        hash ^= data[i];
        hash *= 16777619u;
    }
    return hash;
}

bool probeI2cAddress(uint8_t address) {
    Wire.beginTransmission(address);
    return Wire.endTransmission() == 0;
}

}  // namespace

DisplayManager::DisplayManager(uint8_t primaryAddress, uint8_t alternateAddress, bool useSh1106, uint8_t contrast, unsigned int co2AlertPpm, float tempAlertCelsius)
    : primaryAddress_(primaryAddress),
      alternateAddress_(alternateAddress),
      useSh1106_(useSh1106),
      contrast_(contrast),
      co2AlertPpm_(co2AlertPpm),
      tempAlertCelsius_(tempAlertCelsius) {
    memset(bootSteps_, 0, sizeof(bootSteps_));
}

U8G2& displayInstance(bool useSh1106) {
    return useSh1106 ? static_cast<U8G2&>(u8g2Sh1106) : static_cast<U8G2&>(u8g2Ssd1306);
}

bool DisplayManager::begin() {
    // The bus is already initialised by the sensor layer; never re-init it here.
    uint8_t found = 0;
    if (probeI2cAddress(primaryAddress_)) {
        found = primaryAddress_;
    } else if (probeI2cAddress(alternateAddress_)) {
        found = alternateAddress_;
    }
    if (found == 0) {
        ready_ = false;
        return false;
    }

    U8G2& u8g2 = displayInstance(useSh1106_);
    u8g2.setI2CAddress(found << 1);
    u8g2.begin();
    u8g2.setContrast(contrast_);
    u8g2.setFontMode(1);
    u8g2.setFontDirection(0);

    address_ = found;
    ready_ = true;
    return true;
}

bool DisplayManager::isReady() const {
    return ready_;
}

uint8_t DisplayManager::resolvedAddress() const {
    return address_;
}

void DisplayManager::noteBootStep(const char* step) {
    if (bootStepCount_ >= BOOT_STEP_LINES) {
        // rotate steps up, keep the most recent ones
        for (int i = 0; i < BOOT_STEP_LINES - 1; i++) {
            strncpy(bootSteps_[i], bootSteps_[i + 1], sizeof(bootSteps_[i]));
        }
        bootStepCount_ = BOOT_STEP_LINES - 1;
    }
    strncpy(bootSteps_[bootStepCount_], step, sizeof(bootSteps_[bootStepCount_]) - 1);
    bootSteps_[bootStepCount_][sizeof(bootSteps_[bootStepCount_]) - 1] = '\0';
    bootStepCount_++;
}

void DisplayManager::configureTiming(unsigned long faceMs, unsigned long environmentMs, unsigned long diagnosticsMs, unsigned long alertMs, unsigned long frameMs) {
    timing_.faceMs = faceMs;
    timing_.environmentMs = environmentMs;
    timing_.diagnosticsMs = diagnosticsMs;
    timing_.alertMs = alertMs;
    frameMs_ = frameMs;
}

void DisplayManager::update(const NodeStatus& status, unsigned long nowMs) {
    if (!ready_) {
        return;
    }
    if (nowMs - lastFrameAtMs_ < frameMs_) {
        return;
    }
    lastFrameAtMs_ = nowMs;

    DisplayInputs inputs;
    inputs.booting = status.booting;
    inputs.wifiConnected = status.wifiConnected;
    inputs.hasAlert = hasActiveAlert(status, co2AlertPpm_, tempAlertCelsius_);
    inputs.houseMoodActive = status.houseMood != HouseMood::None;

    const DisplayScreen screen = resolveDisplayScreen(inputs, timing_, rotation_, nowMs);
    render(status, screen, nowMs);
}

void DisplayManager::render(const NodeStatus& status, DisplayScreen screen, unsigned long nowMs) {
    U8G2& u8g2 = displayInstance(useSh1106_);
    u8g2.clearBuffer();

    switch (screen) {
        case DisplayScreen::Boot: renderBoot(); break;
        case DisplayScreen::Face: renderFace(status, nowMs); break;
        case DisplayScreen::Environment: renderEnvironment(status); break;
        case DisplayScreen::Diagnostics: renderDiagnostics(status); break;
        case DisplayScreen::Alert: renderAlert(status); break;
        case DisplayScreen::Offline: renderOffline(); break;
    }

    // Dirty-check: transfer only when pixels actually changed. Static screens
    // cost zero I2C bus time after the first draw.
    const uint8_t* buffer = u8g2.getBufferPtr();
    const uint32_t hash = fnv1aHash(buffer, 1024);
    if (hash != lastBufferHash_ || screen != lastScreen_) {
        u8g2.sendBuffer();
        lastBufferHash_ = hash;
        lastScreen_ = screen;
    }
}

void DisplayManager::renderBoot() {
    U8G2& u8g2 = displayInstance(useSh1106_);
    u8g2.setFont(u8g2_font_6x10_tr);
    u8g2.drawStr(0, 10, "NELSON NODE");
    u8g2.drawStr(0, 21, "Inicializando...");
    for (int i = 0; i < bootStepCount_ && i < BOOT_STEP_LINES; i++) {
        u8g2.drawStr(0, 33 + i * LINE_HEIGHT, bootSteps_[i]);
    }
}

void DisplayManager::renderFace(const NodeStatus& status, unsigned long nowMs) {
    U8G2& u8g2 = displayInstance(useSh1106_);

    FaceExpressionInputs exprInputs;
    exprInputs.wifiConnected = status.wifiConnected;
    exprInputs.mqttConnected = status.mqttConnected;
    exprInputs.audioPlaying = status.audioPlaying;
    exprInputs.motionRecentlyDetected = status.radarStateKnown && status.radarMotionDetected;
    exprInputs.extendedInactivity = status.extendedInactivity;
    exprInputs.faultActive = status.sensorFault || status.connectivityFaultProlonged;
    exprInputs.houseMood = status.houseMood;

    const FaceExpression expression = resolveFaceExpression(exprInputs);
    const FaceFrame frame = computeFaceFrame(expression, nowMs);

    // Burn-in mitigation: the whole face drifts horizontally 0..2 px depending
    // on the rotation cycle, so static pixels do not age uniformly.
    const int jitterX = static_cast<int>((nowMs / (timing_.faceMs * 3)) % 3);

    const int leftEyeX = 44 + jitterX + frame.eyeOffsetX;
    const int rightEyeX = 84 + jitterX + frame.eyeOffsetX;
    const int eyeY = 22 + frame.eyeOffsetY;

    if (frame.eyesOpen) {
        u8g2.drawDisc(leftEyeX, eyeY, frame.eyeRadius);
        u8g2.drawDisc(rightEyeX, eyeY, frame.eyeRadius);
        if (frame.sleepyLids) {
            // upper lid lines give a sleepy look
            u8g2.drawLine(leftEyeX - frame.eyeRadius, eyeY - frame.eyeRadius, leftEyeX + frame.eyeRadius, eyeY - frame.eyeRadius);
            u8g2.drawLine(rightEyeX - frame.eyeRadius, eyeY - frame.eyeRadius, rightEyeX + frame.eyeRadius, eyeY - frame.eyeRadius);
        }
    } else {
        u8g2.drawLine(leftEyeX - frame.eyeRadius, eyeY, leftEyeX + frame.eyeRadius, eyeY);
        u8g2.drawLine(rightEyeX - frame.eyeRadius, eyeY, rightEyeX + frame.eyeRadius, eyeY);
    }

    const int mouthX = 64 + jitterX;
    const int mouthY = 42;
    if (frame.mouthOpen > 0) {
        // speaking mouth: filled ellipse with animated opening
        u8g2.drawEllipse(mouthX, mouthY, 8, frame.mouthOpen + 1, U8G2_DRAW_ALL);
    } else if (frame.mouthSmile) {
        u8g2.drawEllipse(mouthX, mouthY - 4, 10, 7, U8G2_DRAW_LOWER_LEFT | U8G2_DRAW_LOWER_RIGHT);
    } else {
        u8g2.drawLine(mouthX - 8, mouthY, mouthX + 8, mouthY);
    }

    // Bottom label reports only real, verified connectivity — never "Nelson online".
    u8g2.setFont(u8g2_font_6x10_tr);
    const char* label;
    const bool houseLabel = status.houseMood != HouseMood::None && status.houseLabel != nullptr && status.houseLabel[0] != '\0';
    if (status.wifiConnected && status.mqttConnected && houseLabel) {
        label = status.houseLabel;
    } else if (status.wifiConnected && status.mqttConnected) {
        label = status.audioPlaying ? "REPRODUZINDO AUDIO" : "OBSERVER ATIVO";
    } else if (status.wifiConnected) {
        label = "MQTT INDISPONIVEL";
    } else {
        label = "SEM CONEXAO";
    }
    const int labelWidth = u8g2.getStrWidth(label);
    u8g2.drawStr((SCREEN_WIDTH - labelWidth) / 2, 62, label);
}

void DisplayManager::renderEnvironment(const NodeStatus& status) {
    U8G2& u8g2 = displayInstance(useSh1106_);
    u8g2.setFont(u8g2_font_6x10_tr);
    u8g2.drawStr(0, 9, "NELSON | AMBIENTE");
    u8g2.drawHLine(0, 11, SCREEN_WIDTH);
    u8g2.drawStr(0, 22, formatTempLine(status).c_str());
    u8g2.drawStr(0, 32, formatHumLine(status).c_str());
    u8g2.drawStr(0, 42, formatCo2Line(status).c_str());
    u8g2.drawStr(0, 52, formatLuxLine(status).c_str());
    u8g2.drawStr(0, 62, formatRadarLine(status).c_str());
}

void DisplayManager::renderDiagnostics(const NodeStatus& status) {
    U8G2& u8g2 = displayInstance(useSh1106_);
    u8g2.setFont(u8g2_font_5x8_tr);
    int y = 7;
    u8g2.drawStr(0, y, "DIAGNOSTICO");
    u8g2.drawHLine(0, 9, SCREEN_WIDTH);
    y = 17;
    u8g2.drawStr(0, y, diagLine("WIFI", diagFromConnectivity(status.wifiConnected)).c_str());
    y += 8;
    u8g2.drawStr(0, y, diagLine("MQTT", status.wifiConnected ? diagFromConnectivity(status.mqttConnected) : DiagState::Disconnected).c_str());
    y += 8;
    u8g2.drawStr(0, y, diagLine("DHT22", diagFromSensor(status.dhtOk)).c_str());
    y += 8;
    u8g2.drawStr(0, y, diagLine("BH1750", diagFromSensor(status.lightSensorOk)).c_str());
    y += 8;
    u8g2.drawStr(0, y, diagLine("SCD40", diagFromSensor(status.co2SensorOk)).c_str());
    y += 8;
    u8g2.drawStr(0, y, diagLine("RADAR", diagFromSensor(status.radarOk)).c_str());
    y += 8;
    u8g2.drawStr(0, y, diagLine("AUDIO", diagFromSensor(status.audioServiceReady)).c_str());
}

void DisplayManager::renderAlert(const NodeStatus& status) {
    U8G2& u8g2 = displayInstance(useSh1106_);
    u8g2.setFont(u8g2_font_6x10_tr);
    u8g2.drawStr(0, 10, "! ALERTAS !");
    u8g2.drawHLine(0, 13, SCREEN_WIDTH);
    const AlertList alerts = evaluateAlerts(status, co2AlertPpm_, tempAlertCelsius_);
    for (int i = 0; i < alerts.count; i++) {
        u8g2.drawStr(0, 25 + i * LINE_HEIGHT, alerts.items[i].c_str());
    }
    if (alerts.count == 0) {
        u8g2.drawStr(0, 25, "nenhum alerta ativo");
    }
}

void DisplayManager::renderOffline() {
    U8G2& u8g2 = displayInstance(useSh1106_);
    u8g2.setFont(u8g2_font_6x10_tr);
    u8g2.drawStr(28, 20, "OFFLINE");
    u8g2.drawHLine(0, 24, SCREEN_WIDTH);
    u8g2.drawStr(0, 38, "WIFI DESCONECTADO");
    u8g2.drawStr(0, 50, "tentando reconectar");
    u8g2.drawStr(0, 62, "sensores continuam");
}

#else  // native test environment: hardware-free stub

DisplayManager::DisplayManager(uint8_t primaryAddress, uint8_t alternateAddress, bool useSh1106, uint8_t contrast, unsigned int co2AlertPpm, float tempAlertCelsius)
    : primaryAddress_(primaryAddress),
      alternateAddress_(alternateAddress),
      useSh1106_(useSh1106),
      contrast_(contrast),
      co2AlertPpm_(co2AlertPpm),
      tempAlertCelsius_(tempAlertCelsius) {}

bool DisplayManager::begin() { return false; }
bool DisplayManager::isReady() const { return false; }
uint8_t DisplayManager::resolvedAddress() const { return 0; }
void DisplayManager::noteBootStep(const char*) {}
void DisplayManager::configureTiming(unsigned long, unsigned long, unsigned long, unsigned long, unsigned long) {}
void DisplayManager::update(const NodeStatus&, unsigned long) {}
void DisplayManager::render(const NodeStatus&, DisplayScreen, unsigned long) {}
void DisplayManager::renderBoot() {}
void DisplayManager::renderFace(const NodeStatus&, unsigned long) {}
void DisplayManager::renderEnvironment(const NodeStatus&) {}
void DisplayManager::renderDiagnostics(const NodeStatus&) {}
void DisplayManager::renderAlert(const NodeStatus&) {}
void DisplayManager::renderOffline() {}

#endif
