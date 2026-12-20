#include "GpioPresenceSensor.h"

#include "AppConfig.h"

GpioPresenceSensor::GpioPresenceSensor(int pin)
    : pin_(pin), ready_(false), lastLineState_(DigitalLineState::Floating) {}

void GpioPresenceSensor::begin() {
    pinMode(pin_, INPUT_PULLDOWN);
    ready_ = true;
}

PresenceReading GpioPresenceSensor::read() {
    if (!ready_) {
        PresenceReading reading;
        reading.isValid = false;
        return reading;
    }

    // Uma saida ativa do sensor vence os pulls internos; linha solta os acompanha.
    pinMode(pin_, INPUT_PULLUP);
    delayMicroseconds(DIGITAL_LINE_PROBE_SETTLE_US);
    bool highWithPullUp = digitalRead(pin_) == HIGH;

    pinMode(pin_, INPUT_PULLDOWN);
    delayMicroseconds(DIGITAL_LINE_PROBE_SETTLE_US);
    bool highWithPullDown = digitalRead(pin_) == HIGH;

    lastLineState_ = classifyDigitalLine(highWithPullUp, highWithPullDown);
    return presenceFromLineState(lastLineState_);
}

void GpioPresenceSensor::readInto(EnvironmentReading& reading) {
    PresenceReading presence = read();
    if (presence.isValid) {
        reading.presenceDetected = presence.presenceDetected;
        reading.hasPresence = true;
    }
}

bool GpioPresenceSensor::isReady() const {
    return ready_;
}

DigitalLineState GpioPresenceSensor::lastLineState() const {
    return lastLineState_;
}
