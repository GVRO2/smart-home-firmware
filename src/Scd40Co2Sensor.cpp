#include "Scd40Co2Sensor.h"

Scd40Co2Sensor::Scd40Co2Sensor(uint8_t address, TwoWire& wire)
    : address_(address), wire_(wire), ready_(false), initReason_("not_initialized"),
      hasSerialNumber_(false), serialNumber_(0), consecutiveNotReady_(0), restartCount_(0) {}

void Scd40Co2Sensor::begin() {
    wire_.beginTransmission(address_);
    if (wire_.endTransmission() != 0) {
        ready_ = false;
        initReason_ = "no_i2c_ack";
        return;
    }

    // Pode estar em medicao periodica desde um boot anterior: parar antes de reiniciar.
    sendCommand(SCD4X_CMD_STOP_PERIODIC_MEASUREMENT);
    delay(SCD4X_STOP_PERIODIC_DELAY_MS);

    // Ocioso: o numero de serie prova que o dispositivo em 0x62 e um SCD4x.
    hasSerialNumber_ = readSerialNumber(serialNumber_);

    if (!sendCommand(SCD4X_CMD_START_PERIODIC_MEASUREMENT)) {
        ready_ = false;
        initReason_ = "start_periodic_failed";
        return;
    }

    ready_ = true;
    initReason_ = "ok";
}

Scd4xMeasurement Scd40Co2Sensor::read() {
    Scd4xMeasurement measurement;
    if (!ready_) {
        measurement.reason = "not_initialized";
        return measurement;
    }

    uint8_t statusFrame[SCD4X_WORD_FRAME_SIZE];
    if (!sendCommand(SCD4X_CMD_GET_DATA_READY_STATUS)) {
        measurement.reason = "i2c_write_failed";
        return measurement;
    }
    delay(SCD4X_COMMAND_EXECUTION_DELAY_MS);
    if (!readWords(statusFrame, SCD4X_WORD_FRAME_SIZE)) {
        measurement.reason = "i2c_read_failed";
        return measurement;
    }
    if (!scd4xWordIsValid(statusFrame)) {
        measurement.reason = "crc_mismatch";
        return measurement;
    }
    if (!scd4xDataReady(scd4xWordValue(statusFrame))) {
        // Primeira medicao chega ~5 s apos start_periodic_measurement.
        ++consecutiveNotReady_;
        measurement.reason = "data_not_ready";
        if (!scd4xShouldProbeIdle(consecutiveNotReady_)) {
            return measurement;
        }
        consecutiveNotReady_ = 0;
        uint64_t serial = 0;
        if (!readSerialNumber(serial)) {
            // Recusou o comando de ocioso: segue em medicao periodica, mas sem dado.
            measurement.reason = "data_not_ready_while_periodic";
            return measurement;
        }
        // Respondeu como ocioso: o sensor reiniciou (ex.: queda de alimentacao) e parou de medir.
        ++restartCount_;
        measurement.reason = sendCommand(SCD4X_CMD_START_PERIODIC_MEASUREMENT)
            ? "sensor_was_idle_restarted"
            : "sensor_was_idle_restart_failed";
        return measurement;
    }
    consecutiveNotReady_ = 0;

    uint8_t frame[SCD4X_MEASUREMENT_FRAME_SIZE];
    if (!sendCommand(SCD4X_CMD_READ_MEASUREMENT)) {
        measurement.reason = "i2c_write_failed";
        return measurement;
    }
    delay(SCD4X_COMMAND_EXECUTION_DELAY_MS);
    if (!readWords(frame, SCD4X_MEASUREMENT_FRAME_SIZE)) {
        measurement.reason = "i2c_read_failed";
        return measurement;
    }
    return decodeScd4xMeasurement(frame);
}

bool Scd40Co2Sensor::isReady() const {
    return ready_;
}

const char* Scd40Co2Sensor::initReason() const {
    return initReason_;
}

bool Scd40Co2Sensor::hasSerialNumber() const {
    return hasSerialNumber_;
}

uint64_t Scd40Co2Sensor::serialNumber() const {
    return serialNumber_;
}

unsigned int Scd40Co2Sensor::restartCount() const {
    return restartCount_;
}

bool Scd40Co2Sensor::readSerialNumber(uint64_t& serial) {
    if (!sendCommand(SCD4X_CMD_GET_SERIAL_NUMBER)) {
        return false;
    }
    delay(SCD4X_COMMAND_EXECUTION_DELAY_MS);
    uint8_t frame[SCD4X_MEASUREMENT_FRAME_SIZE];
    if (!readWords(frame, SCD4X_MEASUREMENT_FRAME_SIZE)) {
        return false;
    }
    return decodeScd4xSerialNumber(frame, serial);
}

bool Scd40Co2Sensor::sendCommand(uint16_t command) {
    wire_.beginTransmission(address_);
    wire_.write(static_cast<uint8_t>(command >> 8));
    wire_.write(static_cast<uint8_t>(command & 0xFF));
    return wire_.endTransmission() == 0;
}

bool Scd40Co2Sensor::readWords(uint8_t* frame, size_t frameSize) {
    size_t received = wire_.requestFrom(address_, static_cast<uint8_t>(frameSize));
    if (received != frameSize) {
        while (wire_.available()) {
            wire_.read();
        }
        return false;
    }
    for (size_t i = 0; i < frameSize; ++i) {
        frame[i] = static_cast<uint8_t>(wire_.read());
    }
    return true;
}
