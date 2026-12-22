#pragma once

#include <cstdint>

#include "ota/IOtaUpdater.h"

// Implementação ESP32 do download OTA (NDC-12): HTTPClient + esp_ota_ops,
// escrita em fatias não-bloqueantes curtas para não sufocar o loop do device.
// Verificação de integridade por SHA-256 do manifesto (NDC-13): o hash é
// calculado incrementalmente durante a escrita e conferido no final — imagem
// corrompida ou adulterada nunca é ativada.
//
// Limites honestos desta classe: compile-checked apenas. O comportamento real
// (redes ruins, queda no meio, rollback) só é validado no ensaio físico —
// exatamente o que o protocolo de estabilidade elétrica protege.
class Esp32OtaUpdater final : public IOtaUpdater {
public:
    bool begin(const OtaManifest& manifest) override;
    StepResult step() override;
    void abort() override;

private:
    enum class Phase : uint8_t { IDLE, STREAMING, DONE };
    Phase phase_ = Phase::IDLE;
    OtaManifest manifest_;
    void* updateHandle_ = nullptr;  // opaco: UpdateClass do Arduino, isolado aqui
    uint32_t written_ = 0;

    bool writeNextChunk();
    bool verifyAndFinalize();
};
