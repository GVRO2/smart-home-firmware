#pragma once

#include "IndicatorState.h"

// Hardware driver for the two indicator LEDs (red GPIO 18, green GPIO 19).
// Non-blocking: update() applies the arbitrated modes from the current
// NodeStatus-derived inputs and only touches the pins when the output changes.
class StatusIndicators {
public:
    StatusIndicators(int redPin, int greenPin);

    bool begin();
    void update(const IndicatorInputs& inputs, unsigned long nowMs);

private:
    void applyPin(int pin, LedPatternMode mode, unsigned long nowMs, bool& lastLevel, bool& initialized);

    int redPin_;
    int greenPin_;
    bool redLevel_ = false;
    bool greenLevel_ = false;
    bool redInitialized_ = false;
    bool greenInitialized_ = false;
};
