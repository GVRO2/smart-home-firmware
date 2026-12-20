#include "StatusIndicators.h"

#ifdef ARDUINO
#include <Arduino.h>
#endif

StatusIndicators::StatusIndicators(int redPin, int greenPin)
    : redPin_(redPin), greenPin_(greenPin) {}

bool StatusIndicators::begin() {
#ifdef ARDUINO
    pinMode(redPin_, OUTPUT);
    pinMode(greenPin_, OUTPUT);
    digitalWrite(redPin_, LOW);
    digitalWrite(greenPin_, LOW);
    return true;
#else
    return false;
#endif
}

void StatusIndicators::applyPin(int pin, LedPatternMode mode, unsigned long nowMs, bool& lastLevel, bool& initialized) {
#ifdef ARDUINO
    const bool level = ledPatternIsOn(mode, nowMs);
    if (!initialized || level != lastLevel) {
        digitalWrite(pin, level ? HIGH : LOW);
        lastLevel = level;
        initialized = true;
    }
#else
    (void)pin; (void)mode; (void)nowMs; (void)lastLevel; (void)initialized;
#endif
}

void StatusIndicators::update(const IndicatorInputs& inputs, unsigned long nowMs) {
    const IndicatorModes modes = resolveIndicatorModes(inputs);
    applyPin(redPin_, modes.red, nowMs, redLevel_, redInitialized_);
    applyPin(greenPin_, modes.green, nowMs, greenLevel_, greenInitialized_);
}
