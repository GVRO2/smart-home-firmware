#pragma once

#include <cstdint>

// Radar como presenca real (spec-lite-radar-presence.md §4). O RCWL-0516 mede
// MOVIMENTO, nao presenca: a ocupacao e derivada por histerese temporal.
// - Ocupar e imediato no primeiro movimento (falso positivo e barato).
// - Liberar exige a janela inteira sem nenhum movimento; qualquer disparo, ou
//   o pino segurado em alto, reinicia a janela (falso negativo e caro).
// - Reboot zera o estado: o device nao sabe o que houve enquanto estava fora.
// Aritmetica em uint32 com subtracao, segura na volta do millis() (~49 dias).
namespace sensors {

// Valor inicial PROVISORIO: a spec manda medir antes de fixar. O payload
// publica motionEventCount para essa medicao.
constexpr uint32_t kPresenceClearAfterMs = 300000;  // 5 min

class PresenceTracker {
public:
    explicit PresenceTracker(uint32_t clearAfterMs = kPresenceClearAfterMs)
        : clearAfterMs_(clearAfterMs) {}

    void observe(bool sampleValid, bool motionDetected, uint32_t nowMs) {
        sensorValid_ = sampleValid;
        const bool motion = sampleValid && motionDetected;
        if (motion) {
            if (!motionActive_) ++motionEventCount_;
            motionActive_ = true;
            lastMotionMs_ = nowMs;
            hasSeenMotion_ = true;
            occupied_ = true;
            return;
        }
        motionActive_ = false;
        if (occupied_ && nowMs - lastMotionMs_ >= clearAfterMs_) {
            occupied_ = false;
        }
    }

    bool occupied() const { return occupied_; }
    bool motionActive() const { return motionActive_; }
    bool sensorValid() const { return sensorValid_; }
    bool hasSeenMotion() const { return hasSeenMotion_; }
    uint32_t lastMotionUptimeMs() const { return lastMotionMs_; }
    uint32_t motionEventCount() const { return motionEventCount_; }
    uint32_t clearAfterMs() const { return clearAfterMs_; }

private:
    uint32_t clearAfterMs_;
    bool occupied_ = false;
    bool motionActive_ = false;
    bool sensorValid_ = false;
    bool hasSeenMotion_ = false;
    uint32_t lastMotionMs_ = 0;
    uint32_t motionEventCount_ = 0;
};

}  // namespace sensors
