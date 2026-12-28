#pragma once

#include <cstdint>
#include <cstring>

// Humor da casa no rosto do Nelson (DisplayCommandV1). Pure logic, native-testable.
//
// O Home Assistant manda o humor quando algo real acontece na casa (porta
// destrancada a noite, CO2 subindo, dono chegando). O rosto so mostra o que veio
// de um evento real; nada e inventado aqui. O humor expira sozinho: se o HA cair,
// o rosto volta ao normal no maximo em kHouseMoodMaxDurationMs.
enum class HouseMood {
    None,
    Happy,      // chegada, boas noticias
    Concerned,  // algo pede acao sem urgencia (abrir a janela)
    Alert       // algo pede acao agora (porta destrancada a noite)
};

constexpr uint32_t kHouseMoodDefaultDurationMs = 60000;
constexpr uint32_t kHouseMoodMinDurationMs = 5000;
constexpr uint32_t kHouseMoodMaxDurationMs = 1800000;  // 30 min
constexpr size_t kHouseMoodLabelMax = 16;              // cabe na fonte 6x10 do OLED

inline const char* houseMoodToString(HouseMood mood) {
    switch (mood) {
        case HouseMood::Happy: return "happy";
        case HouseMood::Concerned: return "concerned";
        case HouseMood::Alert: return "alert";
        case HouseMood::None: break;
    }
    return "clear";
}

class HouseMoodState {
public:
    void apply(HouseMood mood, const char* label, uint32_t durationMs, uint32_t nowMs) {
        if (mood == HouseMood::None) {
            clear();
            return;
        }
        mood_ = mood;
        startedAtMs_ = nowMs;
        durationMs_ = durationMs;
        std::memset(label_, 0, sizeof(label_));
        if (label != nullptr) {
            std::strncpy(label_, label, kHouseMoodLabelMax);
        }
    }

    void clear() {
        mood_ = HouseMood::None;
        std::memset(label_, 0, sizeof(label_));
    }

    // Expira por conta propria; aritmetica segura na virada do millis().
    HouseMood current(uint32_t nowMs) {
        if (mood_ != HouseMood::None && nowMs - startedAtMs_ >= durationMs_) {
            clear();
        }
        return mood_;
    }

    const char* label() const { return label_; }

private:
    HouseMood mood_ = HouseMood::None;
    uint32_t startedAtMs_ = 0;
    uint32_t durationMs_ = 0;
    char label_[kHouseMoodLabelMax + 1] = {0};
};
