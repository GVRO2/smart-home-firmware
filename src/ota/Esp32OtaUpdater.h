#pragma once

#include <cstdint>

#include <HTTPClient.h>
#include <mbedtls/sha256.h>

#include "ota/IOtaUpdater.h"

// Implementação ESP32 do download OTA (NDC-12), streaming incremental de
// verdade: cada step() lê no máximo uma fatia pequena e devolve o controle ao
// loop — sensores, MQTT e heartbeat continuam vivos durante todo o download
// (requisito técnico explícito do NDC-12). O estado HTTP/SHA persiste entre
// passos como membros; um servidor que trava no meio do corpo é detectado por
// deadline de stall, nunca por busy-loop.
//
// Limites honestos: compile-checked apenas. Comportamento real de rede,
// queda no meio e rollback só se validam no ensaio físico.
class Esp32OtaUpdater final : public IOtaUpdater {
public:
    Esp32OtaUpdater() = default;

    bool begin(const OtaManifest& manifest) override;
    StepResult step() override;
    void abort() override;

private:
    enum class Phase : uint8_t { IDLE, STREAMING, DONE };

    StepResult finalizeHashAndUpdate();
    void teardown();

    // Fatia por step(): 2 KiB levam poucos milissegundos mesmo em Wi-Fi
    // modesto — o loop do device nunca percebe o download acontecendo.
    static constexpr size_t kChunkBytes = 2048;
    // Sem bytes novos por este tempo = servidor travado ou rede morta.
    static constexpr uint32_t kStallTimeoutMs = 10000;
    static constexpr int kHttpTimeoutMs = 5000;

    Phase phase_ = Phase::IDLE;
    OtaManifest manifest_;
    uint32_t written_ = 0;
    uint32_t lastProgressAtMs_ = 0;

    HTTPClient http_;
    WiFiClient* stream_ = nullptr;  // emprestado do http_, nunca deletar
    mbedtls_sha256_context sha_;
    bool shaInitialized_ = false;
};
