#pragma once

#include <cstdint>
#include <string>

// Boot-scoped identity for the diagnostics core (nelson-device-core T5).
// bootId is an opaque per-boot identifier derived from 64 bits of entropy
// injected by the caller (on-device: esp_random(); tests: deterministic
// values). sequence is a uint32 monotonic counter that restarts every boot;
// together (deviceId, bootId, sequence) they form the contract v2.0 dedupe
// key. No secrets are involved in either value.
class BootIdentity {
public:
    BootIdentity(uint32_t entropyLow, uint32_t entropyHigh)
        : bootId_(formatHex64(entropyHigh, entropyLow)),
          sequence_(0) {}

    const std::string& bootId() const { return bootId_; }

    uint32_t currentSequence() const { return sequence_; }

    uint32_t nextSequence() {
        ++sequence_;
        return sequence_;
    }

private:
    static std::string formatHex64(uint32_t high, uint32_t low) {
        std::string out;
        out.reserve(16);
        appendHex32(out, high);
        appendHex32(out, low);
        return out;
    }

    static void appendHex32(std::string& out, uint32_t value) {
        static const char digits[] = "0123456789abcdef";
        for (int shift = 28; shift >= 0; shift -= 4) {
            out += digits[(value >> shift) & 0xF];
        }
    }

    std::string bootId_;
    uint32_t sequence_;
};
