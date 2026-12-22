#pragma once

#include <cstdint>

#include "OtaManifest.h"

// Porta de hardware para o download/gravação OTA. A implementação ESP32 usa
// HTTPClient + esp_ota_ops; testes nativos usam spy. A interface é orientada a
// passos não-bloqueantes porque o loop do device não pode parar — sensores e
// MQTT continuam vivos durante o download (requisito técnico do NDC-12).
class IOtaUpdater {
public:
    virtual ~IOtaUpdater() = default;

    enum class StepResult : uint8_t {
        IN_PROGRESS = 0,
        COMPLETE_OK = 1,      // download + sha256 conferem; seguro reiniciar
        FAILED_TRANSIENT = 2, // rede caiu etc — cooldown e pode tentar depois
        FAILED_PERMANENT = 3, // hash/size não confere — artefato errado, não retry cego
    };

    // Começa o download do manifesto na partição inativa. false = não conseguiu
    // nem começar (ex.: partição inexistente, memória insuficiente).
    virtual bool begin(const OtaManifest& manifest) = 0;

    // Avança o download em fatias curtas. Chamado a cada loop do firmware.
    virtual StepResult step() = 0;

    // Aborta e limpa qualquer estado parcial.
    virtual void abort() = 0;
};
