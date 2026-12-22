#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// Reset telemetry (nelson idea #7 / NDC-08): turns esp_reset_reason() raw
// codes into stable, machine-readable telemetry. Platform-pure by design —
// the raw reason and persisted counter are injected, so every rule is
// testable off-device. Motivation: production showed spontaneous reboot
// series (3 bootIds in < 1 h, evidence-t17-physical) with zero explaining
// telemetry; the reset cause is the single most valuable missing datum.
//
// esp32 esp_reset_reason_t values: UNKNOWN=0 POWERON=1 EXT=2 SW=3 PANIC=4
// INT_WDT=5 TASK_WDT=6 WDT=7 DEEPSLEEP=8 BROWNOUT=9 SDIO=10.
namespace resettelemetry {

enum class CauseClass { PowerCycle, Brownout, Watchdog, Crash, Planned, Other };

inline const char* causeName(int rawReason) {
    switch (rawReason) {
        case 0: return "unknown";
        case 1: return "poweron";
        case 2: return "ext";
        case 3: return "sw";
        case 4: return "panic";
        case 5: return "int_wdt";
        case 6: return "task_wdt";
        case 7: return "wdt";
        case 8: return "deepsleep";
        case 9: return "brownout";
        case 10: return "sdio";
        default: break;
    }
    if (rawReason < 0) return "unknown";
    // forward compatibility: unknown future codes are still stable telemetry.
    // static ring of small buffers so repeated calls with different codes
    // don't clobber each other within one message build.
    static char buffers[4][16];
    static int slot = 0;
    slot = (slot + 1) % 4;
    std::snprintf(buffers[slot], sizeof(buffers[slot]), "code_%d", rawReason);
    return buffers[slot];
}

inline CauseClass classify(int rawReason) {
    switch (rawReason) {
        case 1: return CauseClass::PowerCycle;
        case 9: return CauseClass::Brownout;
        case 5:
        case 6:
        case 7: return CauseClass::Watchdog;
        case 4: return CauseClass::Crash;
        case 3:
        case 8: return CauseClass::Planned;
        default: return CauseClass::Other;
    }
}

// RTC memory semantics: freshly powered hardware reads zeroed memory; power
// loss is the only reset that zeroes it. On poweron the count restarts at 1
// (this boot), on any other cause it increments — making reboot loops
// directly visible as a growing count between power cycles.
inline uint32_t nextBootCount(uint32_t persisted, int rawReason) {
    if (rawReason == 1) return 1;
    return persisted + 1;
}

inline std::string bootEventSuffix(int rawReason, uint32_t bootCount) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "resetReason=%s bootCount=%u",
                  causeName(rawReason), static_cast<unsigned>(bootCount));
    return std::string(buf);
}

}  // namespace resettelemetry
