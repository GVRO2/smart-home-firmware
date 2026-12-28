#pragma once

#include <cstdint>

// Politica de sinal do Wi-Fi (2026-12-27). Uma rede a -85 dBm "conecta", mas o
// MQTT cai por keepalive a cada 1-2 min. Por isso:
// 1) na escolha, rede com sinal utilizavel vem antes de rede fraca; entre redes do
//    mesmo grupo vale a prioridade do dono e, no empate, o RSSI;
// 2) ja conectada, media de RSSI abaixo do limite de fraco por 60 s seguidos
//    pede uma troca, no maximo a cada 10 min e nunca com audio/OTA em andamento.
// A troca em si (scan + so desconectar se houver alternativa boa) fica no
// WiFiConnection; aqui e logica pura, testada nativamente.
namespace connectivity {

constexpr int kWifiUsableRssiDbm = -75;
constexpr int kWifiWeakRssiDbm = -80;
constexpr uint32_t kWifiWeakForMs = 60000;
constexpr uint32_t kWifiRoamCooldownMs = 600000;
constexpr uint32_t kWifiRssiSampleMs = 1000;

inline bool wifiRssiUsable(int rssiDbm) { return rssiDbm >= kWifiUsableRssiDbm; }

// true quando a rede A deve ser tentada antes da rede B.
inline bool wifiCandidateBefore(int priorityA, int rssiA, int priorityB, int rssiB) {
    const bool usableA = wifiRssiUsable(rssiA);
    const bool usableB = wifiRssiUsable(rssiB);
    if (usableA != usableB) return usableA;
    if (priorityA != priorityB) return priorityA > priorityB;
    return rssiA > rssiB;
}

class WeakSignalRoamer {
public:
    // true quando vale procurar uma rede melhor agora.
    bool observe(bool connected, int rssiDbm, uint32_t nowMs, bool roamAllowed) {
        if (!connected) {
            hasEma_ = false;
            weak_ = false;
            return false;
        }
        if (!hasEma_ || nowMs - lastSampleMs_ >= kWifiRssiSampleMs) {
            ema_ = hasEma_ ? ema_ * 0.8f + static_cast<float>(rssiDbm) * 0.2f : static_cast<float>(rssiDbm);
            hasEma_ = true;
            lastSampleMs_ = nowMs;
        }
        if (ema_ >= static_cast<float>(kWifiWeakRssiDbm)) {
            weak_ = false;
            return false;
        }
        if (!weak_) {
            weak_ = true;
            weakSinceMs_ = nowMs;
        }
        if (!roamAllowed) return false;
        if (nowMs - weakSinceMs_ < kWifiWeakForMs) return false;
        if (roamedOnce_ && nowMs - lastRoamMs_ < kWifiRoamCooldownMs) return false;
        return true;
    }

    void noteRoamAttempt(uint32_t nowMs) {
        roamedOnce_ = true;
        lastRoamMs_ = nowMs;
        weak_ = false;
        ++roamAttempts_;
    }

    float averageRssi() const { return ema_; }
    bool hasAverage() const { return hasEma_; }
    bool weak() const { return weak_; }
    uint32_t roamAttempts() const { return roamAttempts_; }

private:
    float ema_ = 0.0f;
    bool hasEma_ = false;
    uint32_t lastSampleMs_ = 0;
    bool weak_ = false;
    uint32_t weakSinceMs_ = 0;
    bool roamedOnce_ = false;
    uint32_t lastRoamMs_ = 0;
    uint32_t roamAttempts_ = 0;
};

}  // namespace connectivity
