#pragma once

#include <stdint.h>

#include "DisplayStateMachine.h"
#include "NodeStatus.h"

// DisplayManager owns the OLED (I2C, shared bus with BH1750 + SCD40) and the
// screen rotation. Fully optional: if the module is absent or fails to init,
// begin() returns false and every update() is a no-op — environmental sensing,
// MQTT and audio are never affected by the display.
//
// I2C bus protection: full-screen transfers (~1 KB) only happen when the
// rendered content actually changed (dirty-check via buffer hash) and never
// more often than DisplayTimingConfig::frameMs. Static screens therefore cost
// zero bus time once drawn.
class DisplayManager {
public:
    DisplayManager(uint8_t primaryAddress, uint8_t alternateAddress, bool useSh1106, uint8_t contrast, unsigned int co2AlertPpm = 1000, float tempAlertCelsius = 30.0f);

    bool begin();
    bool isReady() const;
    uint8_t resolvedAddress() const;

    // Boot progress reporting: main setup() notes each real init step.
    void noteBootStep(const char* step);

    // Centralised, versioned timing config (mission: intervals in config).
    void configureTiming(unsigned long faceMs, unsigned long environmentMs, unsigned long diagnosticsMs, unsigned long alertMs, unsigned long frameMs);

    void update(const NodeStatus& status, unsigned long nowMs);

private:
    void render(const NodeStatus& status, DisplayScreen screen, unsigned long nowMs);
    void renderBoot();
    void renderFace(const NodeStatus& status, unsigned long nowMs);
    void renderEnvironment(const NodeStatus& status);
    void renderDiagnostics(const NodeStatus& status);
    void renderAlert(const NodeStatus& status);
    void renderOffline();

    uint8_t primaryAddress_;
    uint8_t alternateAddress_;
    bool useSh1106_;
    uint8_t contrast_;
    unsigned int co2AlertPpm_ = 1000;
    float tempAlertCelsius_ = 30.0f;
    bool ready_ = false;
    uint8_t address_ = 0;

    DisplayRotation rotation_;
    DisplayTimingConfig timing_;
    DisplayScreen lastScreen_ = DisplayScreen::Boot;
    unsigned long lastFrameAtMs_ = 0;
    uint32_t lastBufferHash_ = 0;
    unsigned long frameMs_ = 120;

    static constexpr int BOOT_STEP_LINES = 4;
    char bootSteps_[BOOT_STEP_LINES][24];
    int bootStepCount_ = 0;
};
