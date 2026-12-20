#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "Scd4xProtocol.h"

// SCD40 no barramento I2C compartilhado com o BH1750.
// Pre-condicao: Wire.begin(SDA, SCL) ja executado (Bh1750LightSensor::begin).
class Scd40Co2Sensor {
public:
    Scd40Co2Sensor(uint8_t address, TwoWire& wire);
    void begin();
    Scd4xMeasurement read();
    bool isReady() const;
    const char* initReason() const;
    bool hasSerialNumber() const;
    uint64_t serialNumber() const;
    unsigned int restartCount() const;

private:
    bool sendCommand(uint16_t command);
    bool readWords(uint8_t* frame, size_t frameSize);
    bool readSerialNumber(uint64_t& serial);

    uint8_t address_;
    TwoWire& wire_;
    bool ready_;
    const char* initReason_;
    bool hasSerialNumber_;
    uint64_t serialNumber_;
    unsigned int consecutiveNotReady_;
    unsigned int restartCount_;
};
