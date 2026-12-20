#pragma once

#include <stddef.h>
#include <stdint.h>

// Protocolo I2C do Sensirion SCD4x (SCD40/SCD41), sem dependencia de Arduino.
// Cada palavra de 16 bits vem seguida de um CRC-8 (polinomio 0x31, inicio 0xFF).

constexpr uint16_t SCD4X_CMD_START_PERIODIC_MEASUREMENT = 0x21B1;
constexpr uint16_t SCD4X_CMD_STOP_PERIODIC_MEASUREMENT = 0x3F86;
constexpr uint16_t SCD4X_CMD_GET_DATA_READY_STATUS = 0xE4B8;
constexpr uint16_t SCD4X_CMD_READ_MEASUREMENT = 0xEC05;
// So responde com o sensor ocioso; em medicao periodica o comando e recusado (NACK).
constexpr uint16_t SCD4X_CMD_GET_SERIAL_NUMBER = 0x3682;

constexpr unsigned long SCD4X_STOP_PERIODIC_DELAY_MS = 500;
constexpr unsigned long SCD4X_COMMAND_EXECUTION_DELAY_MS = 1;
constexpr size_t SCD4X_WORD_FRAME_SIZE = 3;
constexpr size_t SCD4X_MEASUREMENT_FRAME_SIZE = 9;
// Ciclos seguidos sem dado antes de verificar se o sensor voltou ao modo ocioso.
constexpr unsigned int SCD4X_MAX_NOT_READY_CYCLES = 3;

struct Scd4xMeasurement {
    bool isValid = false;
    uint16_t co2Ppm = 0;
    float temperatureCelsius = 0.0f;
    float humidityPercentage = 0.0f;
    const char* reason = "not_read";
};

inline uint8_t scd4xCrc8(const uint8_t* data, size_t length) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x31) : static_cast<uint8_t>(crc << 1);
        }
    }
    return crc;
}

inline bool scd4xWordIsValid(const uint8_t* wordFrame) {
    return scd4xCrc8(wordFrame, 2) == wordFrame[2];
}

inline uint16_t scd4xWordValue(const uint8_t* wordFrame) {
    return static_cast<uint16_t>((wordFrame[0] << 8) | wordFrame[1]);
}

// Dado pronto quando os 11 bits menos significativos do status nao sao zero.
inline bool scd4xDataReady(uint16_t status) {
    return (status & 0x07FF) != 0;
}

inline bool scd4xShouldProbeIdle(unsigned int consecutiveNotReady) {
    return consecutiveNotReady >= SCD4X_MAX_NOT_READY_CYCLES;
}

// Numero de serie: 3 palavras de 16 bits (48 bits), cada uma com CRC.
inline bool decodeScd4xSerialNumber(const uint8_t* frame, uint64_t& serial) {
    uint64_t value = 0;
    for (size_t word = 0; word < 3; ++word) {
        const uint8_t* wordFrame = &frame[word * SCD4X_WORD_FRAME_SIZE];
        if (!scd4xWordIsValid(wordFrame)) {
            return false;
        }
        value = (value << 16) | scd4xWordValue(wordFrame);
    }
    serial = value;
    return true;
}

inline Scd4xMeasurement decodeScd4xMeasurement(const uint8_t* frame) {
    Scd4xMeasurement measurement;
    for (size_t word = 0; word < 3; ++word) {
        if (!scd4xWordIsValid(&frame[word * SCD4X_WORD_FRAME_SIZE])) {
            measurement.reason = "crc_mismatch";
            return measurement;
        }
    }

    uint16_t co2 = scd4xWordValue(&frame[0]);
    if (co2 == 0) {
        measurement.reason = "co2_zero";
        return measurement;
    }

    uint16_t rawTemperature = scd4xWordValue(&frame[3]);
    uint16_t rawHumidity = scd4xWordValue(&frame[6]);

    measurement.isValid = true;
    measurement.reason = "ok";
    measurement.co2Ppm = co2;
    measurement.temperatureCelsius = -45.0f + 175.0f * static_cast<float>(rawTemperature) / 65535.0f;
    measurement.humidityPercentage = 100.0f * static_cast<float>(rawHumidity) / 65535.0f;
    return measurement;
}
