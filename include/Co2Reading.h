#pragma once

#include <stdint.h>

#include "EnvironmentReading.h"
#include "Scd4xProtocol.h"

// Faixa aceita pelo backend para co2Ppm (smart-home ADR-019): 0 a 40000 ppm.
constexpr uint16_t CO2_PPM_CONTRACT_MAX = 40000;

// Copia o CO2 do SCD40 para a leitura publicada somente quando a medicao e valida.
// Leitura invalida ou fora do contrato deixa o campo ausente: nenhum valor e inventado.
inline void applyCo2Measurement(EnvironmentReading& reading, const Scd4xMeasurement& measurement) {
    if (!measurement.isValid || measurement.co2Ppm > CO2_PPM_CONTRACT_MAX) {
        return;
    }
    reading.co2Ppm = measurement.co2Ppm;
    reading.hasCo2 = true;
}
