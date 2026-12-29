#pragma once

#include <cstdint>
#include <string>

#include "IOtaSignatureVerifier.h"
#include "IOtaUpdater.h"
#include "OtaManifest.h"
#include "OtaSigningCanonical.h"
#include "OtaStateMachine.h"
#include "OtaTriggerParser.h"

// Orquestrador do ciclo OTA — o nucleo testavel nativamente. Decide aceite de
// trigger (incluindo politica HTTPS e assinatura ECDSA P-256 fail-closed),
// dirige o updater, controla cooldown e a confirmacao de boot.
class OtaUpdateService {
public:
    struct Config {
        std::string deviceTarget;           // ex.: "esp32-bedroom-01"
        std::string currentVersion;         // ex.: "0.1.8"
        uint32_t maxImageBytes = 0;         // capacidade da particao OTA
        uint32_t cooldownMs = 60000;        // espera minima apos falha
        uint32_t confirmTimeoutMs = 120000; // janela para o firmware novo provar vida
        std::string expectedKeyId;          // prefixo SHA-256 (16 hex) da chave publica fixada
        bool requireHttps = true;           // SEC-23: somente HTTPS por padrao
        bool requireSignature = true;       // SEC-12: somente manifesto assinado por padrao
    };

    explicit OtaUpdateService(const Config& config) : config_(config) {}

    // Resultado de um trigger recebido por MQTT — reason estavel para evento
    // de diagnostico, mesmo vocabulario em firmware e em testes.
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
        OtaValidationPolicy policy;
        policy.requireHttps = config_.requireHttps;
        policy.requireSignature = config_.requireSignature;
        policy.expectedKeyId = config_.expectedKeyId;
        OtaValidationResult validation = validator_.validate(
            parsed.manifest, config_.deviceTarget, config_.currentVersion, config_.maxImageBytes, policy);
        if (!validation.accepted) {
            return {false, validation.reason};
        }
        if (config_.requireSignature) {
            if (signatureVerifier_ == nullptr) {
                return {false, "signature_verifier_missing"};
            }
            const std::string canonical = ota_signing::buildOtaCanonicalMessage(parsed.manifest);
            if (!signatureVerifier_->verify(canonical, parsed.manifest.signature)) {
                return {false, "signature_invalid"};
            }
        }
        if (!updater_ || !updater_->begin(parsed.manifest)) {
            // fail() de IDLE nao faz nada por desenho — mas o cooldown aqui e
            // essencial, senao cada trigger repete a tentativa condenada.
            machine_.forceCooldown();
            cooldownStartedMs_ = nowMs;
            return {false, "updater_begin_failed"};
        }
        machine_.begin();
        return {true, "accepted"};
    }

    // Chamado a cada loop do firmware. Retorna true quando o update terminou e
    // o device DEVE reiniciar agora.
    bool loop(uint32_t nowMs) {
        if (machine_.state() == OtaState::DOWNLOADING) {
            IOtaUpdater::StepResult step = updater_->step();
            if (step == IOtaUpdater::StepResult::COMPLETE_OK) {
                machine_.completeDownload();
                return true;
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

    // ---- Confirmacao de boot (roda no firmware NOVO apos o reboot) ----
    enum class BootConfirmDecision : uint8_t {
        KEEP_WAITING = 0,
        MARK_VALID = 1,
        GIVE_UP = 2,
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
    void attachSignatureVerifier(IOtaSignatureVerifier* verifier) { signatureVerifier_ = verifier; }
    OtaState state() const { return machine_.state(); }
    uint32_t confirmTimeoutMs() const { return config_.confirmTimeoutMs; }

private:
    Config config_;
    OtaTriggerParser parser_;
    OtaManifestValidator validator_;
    OtaStateMachine machine_;
    IOtaUpdater* updater_ = nullptr;
    IOtaSignatureVerifier* signatureVerifier_ = nullptr;
    uint32_t cooldownStartedMs_ = 0;
};
