#pragma once

#include <cstdint>

// Máquina de estados do ciclo OTA (NDC-12). O desenho assume o fluxo A/B do
// ESP32: baixar na partição inativa, verificar, rebootar, e o firmware novo se
// auto-confirma ou o bootloader reverte sozinho. Cada transição gera evento de
// diagnóstico — observabilidade é requisito, não luxo (spec.md §R-08).
//
//   IDLE --trigger aceito--> DOWNLOADING --falha--> COOLDOWN --timeout--> IDLE
//   DOWNLOADING --completo+hash ok--> PENDING_REBOOT
//   PENDING_REBOOT --reboot--> (bootloader: firmware novo roda)
//   PENDING_CONFIRM --mqtt conectou--> CONFIRMED --encerra--> IDLE
//   PENDING_CONFIRM --timeout--> (bootloader reverte) ROLLED_BACK -> IDLE
enum class OtaState : uint8_t {
    IDLE = 0,
    DOWNLOADING = 1,
    PENDING_REBOOT = 2,
    PENDING_CONFIRM = 3,
    COOLDOWN = 4,
};

inline const char* otaStateName(OtaState state) {
    switch (state) {
        case OtaState::IDLE: return "idle";
        case OtaState::DOWNLOADING: return "downloading";
        case OtaState::PENDING_REBOOT: return "pending_reboot";
        case OtaState::PENDING_CONFIRM: return "pending_confirm";
        case OtaState::COOLDOWN: return "cooldown";
    }
    return "unknown";
}

class OtaStateMachine {
public:
    // Trigger só é aceito em IDLE. Aceitar em qualquer outro estado criaria
    // corridas entre downloads ou abortaria um update saudável no meio.
    bool canAcceptTrigger() const { return state_ == OtaState::IDLE; }

    bool begin() {
        if (state_ != OtaState::IDLE) {
            return false;
        }
        state_ = OtaState::DOWNLOADING;
        return true;
    }

    bool completeDownload() {
        if (state_ != OtaState::DOWNLOADING) {
            return false;
        }
        state_ = OtaState::PENDING_REBOOT;
        return true;
    }

    // Após o reboot no firmware novo: o bootloader só mantém a imagem se ela
    // for marcada válida; a máquina registra que a confirmação está pendente.
    bool beginPendingConfirm() {
        if (state_ != OtaState::PENDING_REBOOT && state_ != OtaState::IDLE) {
            return false;
        }
        state_ = OtaState::PENDING_CONFIRM;
        return true;
    }

    bool confirm() {
        if (state_ != OtaState::PENDING_CONFIRM) {
            return false;
        }
        state_ = OtaState::IDLE;
        return true;
    }

    // Falha no download/verificação: entra em cooldown para não aceitar
    // trigger novo imediatamente — um emissor quebrado ou malicioso não pode
    // manter o device em loop de download consumindo flash write cycles.
    bool fail() {
        if (state_ == OtaState::DOWNLOADING || state_ == OtaState::PENDING_REBOOT) {
            state_ = OtaState::COOLDOWN;
            return true;
        }
        if (state_ == OtaState::PENDING_CONFIRM) {
            // Falha na confirmação significa rollback — volta direto a IDLE
            // porque a imagem antiga já está no controle.
            state_ = OtaState::IDLE;
            return true;
        }
        return false;
    }

    // Falha antes mesmo do download começar (updater indisponível, particao
    // com defeito): fail() de IDLE é transição ilegal por desenho, mas o
    // cooldown continua necessário — sem ele, um emissor insistente gera
    // tempestade de tentativas condenadas a falhar.
    bool forceCooldown() {
        if (state_ != OtaState::IDLE) {
            return false;
        }
        state_ = OtaState::COOLDOWN;
        return true;
    }

    // Cooldown expira por tempo, decidido pelo chamador (ele conhece o clock).
    bool cooldownElapsed() {
        if (state_ != OtaState::COOLDOWN) {
            return false;
        }
        state_ = OtaState::IDLE;
        return true;
    }

    OtaState state() const { return state_; }

private:
    OtaState state_ = OtaState::IDLE;
};
