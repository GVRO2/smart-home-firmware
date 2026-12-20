#include <unity.h>

#include <stdint.h>

#include "AppConfig.h"
#include "Scd4xProtocol.h"

namespace {
void putWord(uint8_t* frame, int wordIndex, uint16_t value) {
    frame[wordIndex * 3] = static_cast<uint8_t>(value >> 8);
    frame[wordIndex * 3 + 1] = static_cast<uint8_t>(value & 0xFF);
    frame[wordIndex * 3 + 2] = scd4xCrc8(&frame[wordIndex * 3], 2);
}
}

void shouldComputeSensirionCrcReferenceVector() {
    // Vetor de referencia do datasheet Sensirion: CRC-8(0xBEEF) = 0x92.
    const uint8_t data[] = {0xBE, 0xEF};
    TEST_ASSERT_EQUAL_HEX8(0x92, scd4xCrc8(data, 2));
}

void shouldDecodeValidScd4xMeasurement() {
    uint8_t frame[SCD4X_MEASUREMENT_FRAME_SIZE];
    putWord(frame, 0, 500);     // CO2 ppm
    putWord(frame, 1, 0x6667);  // ~25.0 C
    putWord(frame, 2, 0x5EB9);  // ~37.0 %RH

    Scd4xMeasurement measurement = decodeScd4xMeasurement(frame);
    TEST_ASSERT_TRUE(measurement.isValid);
    TEST_ASSERT_EQUAL_UINT16(500, measurement.co2Ppm);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 25.0f, measurement.temperatureCelsius);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 37.0f, measurement.humidityPercentage);
}

void shouldRejectScd4xMeasurementWithBadCrc() {
    uint8_t frame[SCD4X_MEASUREMENT_FRAME_SIZE];
    putWord(frame, 0, 500);
    putWord(frame, 1, 0x6667);
    putWord(frame, 2, 0x5EB9);
    frame[5] ^= 0xFF;  // corrompe o CRC da temperatura

    Scd4xMeasurement measurement = decodeScd4xMeasurement(frame);
    TEST_ASSERT_FALSE(measurement.isValid);
    TEST_ASSERT_EQUAL_STRING("crc_mismatch", measurement.reason);
}

void shouldRejectScd4xMeasurementWithZeroCo2() {
    // O SCD4x devolve CO2 = 0 enquanto nao tem medicao valida.
    uint8_t frame[SCD4X_MEASUREMENT_FRAME_SIZE];
    putWord(frame, 0, 0);
    putWord(frame, 1, 0x6667);
    putWord(frame, 2, 0x5EB9);

    Scd4xMeasurement measurement = decodeScd4xMeasurement(frame);
    TEST_ASSERT_FALSE(measurement.isValid);
    TEST_ASSERT_EQUAL_STRING("co2_zero", measurement.reason);
}

void shouldReadScd4xDataReadyFromLowElevenBits() {
    TEST_ASSERT_FALSE(scd4xDataReady(0x8000));
    TEST_ASSERT_FALSE(scd4xDataReady(0x0000));
    TEST_ASSERT_TRUE(scd4xDataReady(0x8006));
    TEST_ASSERT_TRUE(scd4xDataReady(0x0001));
}

void shouldShareI2cBusBetweenBh1750AndScd40() {
    TEST_ASSERT_EQUAL_HEX8(0x62, SCD40_I2C_ADDRESS);
    TEST_ASSERT_NOT_EQUAL(BH1750_I2C_ADDRESS, SCD40_I2C_ADDRESS);
    TEST_ASSERT_EQUAL_HEX16(0x21B1, SCD4X_CMD_START_PERIODIC_MEASUREMENT);
    TEST_ASSERT_EQUAL_HEX16(0x3F86, SCD4X_CMD_STOP_PERIODIC_MEASUREMENT);
    TEST_ASSERT_EQUAL_HEX16(0xE4B8, SCD4X_CMD_GET_DATA_READY_STATUS);
    TEST_ASSERT_EQUAL_HEX16(0xEC05, SCD4X_CMD_READ_MEASUREMENT);
}

void shouldDecodeScd4xSerialNumberFromThreeWords() {
    uint8_t frame[SCD4X_MEASUREMENT_FRAME_SIZE];
    putWord(frame, 0, 0x1234);
    putWord(frame, 1, 0x5678);
    putWord(frame, 2, 0x9ABC);

    uint64_t serial = 0;
    TEST_ASSERT_TRUE(decodeScd4xSerialNumber(frame, serial));
    TEST_ASSERT_TRUE(serial == 0x123456789ABCULL);
    TEST_ASSERT_EQUAL_HEX16(0x3682, SCD4X_CMD_GET_SERIAL_NUMBER);
}

void shouldRejectScd4xSerialNumberWithBadCrc() {
    uint8_t frame[SCD4X_MEASUREMENT_FRAME_SIZE];
    putWord(frame, 0, 0x1234);
    putWord(frame, 1, 0x5678);
    putWord(frame, 2, 0x9ABC);
    frame[5] ^= 0xFF;

    uint64_t serial = 42;
    TEST_ASSERT_FALSE(decodeScd4xSerialNumber(frame, serial));
    TEST_ASSERT_TRUE(serial == 42ULL);
}

void shouldProbeScd4xIdleOnlyAfterRepeatedNotReady() {
    // Medicao periodica entrega dado a cada 5 s; o ciclo do firmware tambem e de 5 s.
    TEST_ASSERT_FALSE(scd4xShouldProbeIdle(0));
    TEST_ASSERT_FALSE(scd4xShouldProbeIdle(SCD4X_MAX_NOT_READY_CYCLES - 1));
    TEST_ASSERT_TRUE(scd4xShouldProbeIdle(SCD4X_MAX_NOT_READY_CYCLES));
    TEST_ASSERT_TRUE(SCD4X_MAX_NOT_READY_CYCLES * PUBLISH_INTERVAL_MS > 5000UL);
}
