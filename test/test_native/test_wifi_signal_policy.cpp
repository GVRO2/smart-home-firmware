#include <unity.h>

#include "connectivity/WifiSignalPolicy.h"

// Wi-Fi escolhido pelo sinal utilizavel antes da prioridade (2026-12-27): a placa
// conectava numa rede propria a -85 dBm, que "conecta" mas derruba o MQTT a cada
// 1-2 min, em vez da rede reserva a -53 dBm. Prioridade do dono continua valendo
// entre redes utilizaveis. Depois de conectada, sinal fraco sustentado dispara uma
// troca, com cooldown, e nunca durante audio/OTA.

using connectivity::WeakSignalRoamer;
using connectivity::wifiCandidateBefore;

void shouldPreferUsableSignalOverHigherPriority() {
    // propria (prio 3) a -85 vs reserva (prio 1) a -53
    TEST_ASSERT_TRUE(wifiCandidateBefore(1, -53, 3, -85));
    TEST_ASSERT_FALSE(wifiCandidateBefore(3, -85, 1, -53));
}

void shouldKeepOwnerPriorityAmongUsableNetworks() {
    TEST_ASSERT_TRUE(wifiCandidateBefore(3, -70, 1, -50));
    TEST_ASSERT_FALSE(wifiCandidateBefore(1, -50, 3, -70));
}

void shouldKeepPriorityAmongWeakNetworks() {
    TEST_ASSERT_TRUE(wifiCandidateBefore(3, -88, 1, -80));
}

void shouldBreakPriorityTieByRssi() {
    TEST_ASSERT_TRUE(wifiCandidateBefore(2, -60, 2, -70));
    TEST_ASSERT_FALSE(wifiCandidateBefore(2, -70, 2, -60));
}

void shouldNotRoamOnGoodSignal() {
    WeakSignalRoamer roamer;
    for (uint32_t t = 0; t <= 120000; t += 1000) {
        TEST_ASSERT_FALSE(roamer.observe(true, -60, t, true));
    }
}

void shouldRoamAfterSustainedWeakSignal() {
    WeakSignalRoamer roamer;
    bool roam = false;
    uint32_t firedAt = 0;
    for (uint32_t t = 0; t <= 120000 && !roam; t += 1000) {
        roam = roamer.observe(true, -88, t, true);
        firedAt = t;
    }
    TEST_ASSERT_TRUE(roam);
    TEST_ASSERT_TRUE(firedAt >= 60000);
}

void shouldIgnoreBriefDipsInSignal() {
    WeakSignalRoamer roamer;
    for (uint32_t t = 0; t <= 300000; t += 1000) {
        // 20 s fraco seguido de 20 s bom: a media nunca fica fraca 60 s seguidos
        const int rssi = ((t / 20000) % 2 == 0) ? -90 : -60;
        TEST_ASSERT_FALSE(roamer.observe(true, rssi, t, true));
    }
}

void shouldNotRoamWhileBusy() {
    WeakSignalRoamer roamer;
    for (uint32_t t = 0; t <= 200000; t += 1000) {
        TEST_ASSERT_FALSE(roamer.observe(true, -90, t, false));
    }
}

void shouldRespectRoamCooldown() {
    WeakSignalRoamer roamer;
    uint32_t t = 0;
    while (!roamer.observe(true, -90, t, true)) t += 1000;
    roamer.noteRoamAttempt(t);
    const uint32_t first = t;
    bool again = false;
    for (t = first + 1000; t < first + connectivity::kWifiRoamCooldownMs; t += 1000) {
        again = again || roamer.observe(true, -90, t, true);
    }
    TEST_ASSERT_FALSE(again);
    bool later = false;
    for (; t < first + connectivity::kWifiRoamCooldownMs + 120000 && !later; t += 1000) {
        later = roamer.observe(true, -90, t, true);
    }
    TEST_ASSERT_TRUE(later);
}

void shouldResetWeakTimerWhenDisconnected() {
    WeakSignalRoamer roamer;
    for (uint32_t t = 0; t < 50000; t += 1000) roamer.observe(true, -90, t, true);
    roamer.observe(false, 0, 50000, true);
    bool roam = false;
    for (uint32_t t = 51000; t < 100000; t += 1000) roam = roam || roamer.observe(true, -90, t, true);
    TEST_ASSERT_FALSE(roam);
}
