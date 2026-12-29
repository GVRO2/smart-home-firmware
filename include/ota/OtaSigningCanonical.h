#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>

#include "OtaManifest.h"

namespace ota_signing {

constexpr const char* kCanonicalPrefix = "home-ai-ota-v1";
constexpr size_t kKeyIdHexLength = 16;
constexpr size_t kMinDerSignatureBytes = 64;
constexpr size_t kMaxDerSignatureBytes = 80;

inline std::string toLowerAscii(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (c >= 'A' && c <= 'Z') {
            out.push_back(static_cast<char>(c - 'A' + 'a'));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

inline int hexNibble(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

inline bool isHexString(const std::string& hex) {
    for (char c : hex) {
        if (hexNibble(c) < 0) {
            return false;
        }
    }
    return true;
}

inline bool decodeHexBytes(const std::string& hex, uint8_t* out, size_t maxOut, size_t& outLen) {
    outLen = 0;
    if (out == nullptr || hex.empty() || (hex.size() % 2) != 0) {
        return false;
    }
    const size_t byteLen = hex.size() / 2;
    if (byteLen > maxOut) {
        return false;
    }
    for (size_t i = 0; i < byteLen; ++i) {
        const int hi = hexNibble(hex[i * 2]);
        const int lo = hexNibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            outLen = 0;
            return false;
        }
        out[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    outLen = byteLen;
    return true;
}

inline std::string buildOtaCanonicalMessage(const OtaManifest& manifest) {
    return std::string(kCanonicalPrefix) + "\n" +
           manifest.target + "\n" +
           manifest.version + "\n" +
           std::to_string(manifest.sizeBytes) + "\n" +
           toLowerAscii(manifest.sha256) + "\n";
}

}  // namespace ota_signing
