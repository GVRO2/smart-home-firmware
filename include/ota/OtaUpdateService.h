#pragma once

#include <cstdint>
#include <string>

#include "IOtaUpdater.h"
#include "OtaManifest.h"
#include "OtaStateMachine.h"
#include "OtaTriggerParser.h"

// Orquestrador do ciclo OTA — o núcleo testável nativamente. Decide aceite de
// trigger, dirige o updater, controla cooldown e a confirmação de boot.
//
// A confirmação de boot é a peça mais importante do desenho: o firmware novo
// só se marca válido DEPOIS de provar que consegue conectar no MQTT — porque
// um firmware que não conecta é um firmware que não recebe mais updates, ou
// seja, um device preso. Se não confirmar a tempo, o bootloader reverte para a
// imagem anterior sozinho (esp_ota rollback) e o device nunca fica preso.
class OtaUpdateService {
public:
    struct Config {
        std::string deviceTarget;       // ex.: "esp32dev" (target de hardware)
        std::string currentVersion;     // ex.: "0.1.0"
        uint32_t maxImageBytes = 0;     // capacidade da partição OTA
        uint32_t cooldownMs = 60000;    // espera mínima após falha
        uint32_t confirmTimeoutMs = 120000; // janela para o firmware novo provar vida
    };

    explicit OtaUpdateService(const Config& config) : config_(config) {}

    // Resultado de um trigger recebido por MQTT — reason estável para evento
    // de diagnóstico, mesmo vocabulário em firmware e em testes.
    struct TriggerOutcome {
        bool accepted;
        const char* reason;

        TriggerOutcome(bool accepted_, const char* reason_) : accepted(accepted_), reason(reason_) {}
    };

    TriggerOutcome onTriggerPayload(const std::string& payload, uint32_t nowMs) {
        if (!machine_.canAcceptTrigger()) {
            return {false, "busy"};
        }
        OtaTriggerParseResult parsed = parser_.parse(payload);
        if (!parsed.accepted) {
            return {false, parsed.reason};
        }
        OtaValidationResult validation = validator_.validate(
            parsed.manifest, config_.deviceTarget, config_.currentVersion, config_.maxImageBytes);
        if (!validation.accepted) {
            return {false, validation.reason};
        }
        if (!updater_ || !updater_->begin(parsed.manifest)) {
            // fail() de IDLE não faz nada por desenho — mas o cooldown aqui é
            // essencial, senão cada trigger repete a tentativa condenada.
            machine_.forceCooldown();
            cooldownStartedMs_ = nowMs;
            return {false, "updater_begin_failed"};
        }
        machine_.begin();
        return {true, "accepted"};
    }

    // Chamado a cada loop do firmware. Retorna true quando o update terminou e
    // o device DEVE reiniciar agora — o reset em si é responsabilidade do
    // chamador (ele sabe finalizar MQTT/logs com graciosidade antes).
    bool loop(uint32_t nowMs) {
        if (machine_.state() == OtaState::DOWNLOADING) {
            IOtaUpdater::StepResult step = updater_->step();
            if (step == IOtaUpdater::StepResult::COMPLETE_OK) {
                machine_.completeDownload();
                return true;  // hora de reiniciar para o firmware novo
            }
            if (step == IOtaUpdater::StepResult::FAILED_TRANSIENT ||
                step == IOtaUpdater::StepResult::FAILED_PERMANENT) {
                updater_->abort();
                machine_.fail();
                cooldownStartedMs_ = nowMs;
            }
            return false;
        }
        if (machine_.state() == OtaState::COOLDOWN) {
            if (nowMs - cooldownStartedMs_ >= config_.cooldownMs) {
                machine_.cooldownElapsed();
            }
        }
        return false;
    }

    // ---- Confirmação de boot (roda no firmware NOVO após o reboot) ----
    // decideConfirm é pura: dado se o MQTT conectou e quanto tempo passou,
    // responde o que fazer. O chamador aplica a decisão no esp_ota_ops.
    enum class BootConfirmDecision : uint8_t {
        KEEP_WAITING = 0,   // ainda dentro da janela, MQTT não conectou
        MARK_VALID = 1,     // MQTT conectado — firmware novo provou vida
        GIVE_UP = 2,        // janela expirou — deixar o bootloader reverter
    };

    static BootConfirmDecision decideBootConfirm(bool mqttConnected, uint32_t elapsedMs,
                                                 uint32_t confirmTimeoutMs) {
        if (mqttConnected) {
            return BootConfirmDecision::MARK_VALID;
        }
        if (elapsedMs >= confirmTimeoutMs) {
            return BootConfirmDecision::GIVE_UP;
        }
        return BootConfirmDecision::KEEP_WAITING;
    }

    void attachUpdater(IOtaUpdater* updater) { updater_ = updater; }
    OtaState state() const { return machine_.state(); }
    uint32_t confirmTimeoutMs() const { return config_.confirmTimeoutMs; }

private:
    void enterCooldown(uint32_t nowMs) {
        machine_.fail();
        cooldownStartedMs_ = nowMs;
    }

    Config config_;
    OtaTriggerParser parser_;
    OtaManifestValidator validator_;
    OtaStateMachine machine_;
    IOtaUpdater* updater_ = nullptr;
    uint32_t cooldownStartedMs_ = 0;
};
