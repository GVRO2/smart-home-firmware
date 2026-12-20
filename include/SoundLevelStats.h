#pragma once

#include <stddef.h>
#include <stdint.h>

// Estatisticas brutas do ADC do sensor de som (GPIO 34). Uso apenas diagnostico:
// o GPIO 34 nao tem pull interno, entao o firmware nao consegue provar que o
// modulo esta conectado; os valores nao entram no payload MQTT.
struct SoundLevelStats {
    bool isValid = false;
    uint16_t rawMin = 0;
    uint16_t rawMax = 0;
    uint16_t rawAverage = 0;
    uint16_t peakToPeak = 0;
};

inline SoundLevelStats computeSoundLevelStats(const uint16_t* samples, size_t count) {
    SoundLevelStats stats;
    if (samples == nullptr || count == 0) {
        return stats;
    }

    uint32_t sum = 0;
    uint16_t minimum = samples[0];
    uint16_t maximum = samples[0];
    for (size_t i = 0; i < count; ++i) {
        uint16_t value = samples[i];
        sum += value;
        if (value < minimum) {
            minimum = value;
        }
        if (value > maximum) {
            maximum = value;
        }
    }

    stats.isValid = true;
    stats.rawMin = minimum;
    stats.rawMax = maximum;
    stats.rawAverage = static_cast<uint16_t>(sum / count);
    stats.peakToPeak = static_cast<uint16_t>(maximum - minimum);
    return stats;
}
