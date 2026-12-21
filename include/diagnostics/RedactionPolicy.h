#pragma once

#include <cctype>
#include <cstring>
#include <string>

// Redaction policy for diagnostic events (nelson-device-core T6).
// Contract v2.0: no serial number, SSID, password, token or private IP in
// logs. Applied to component, code and message BEFORE any fan-out, so no
// sink (UART, ring, MQTT) can ever receive secret content.
//
// Rules (documented in docs/features/nelson-device-core/redaction-policy.md):
//  1. sensitive key=value / key:value / key-value pairs, where key is one of
//     password, passwd, secret, token, ssid (case-insensitive), are replaced
//     wholesale by "<redacted>" — the key itself is dropped because even a
//     key name can leak context (e.g. the SSID inside "ssid-HomeNet").
//  2. any IPv4 literal (four dot-separated decimal octets) is replaced by
//     "<redacted>". All IPv4s are redacted, public or private: simpler rule,
//     and LAN topology is never needed to interpret a diagnostic event.
//  3. any run of 12+ hexadecimal characters is replaced by "<redacted>" —
//     covers sensor serial numbers and hex-encoded secrets. Side effect, by
//     design: bootIds pasted into messages are also redacted; the canonical
//     bootId lives in the envelope field, never in free text.
//
// Implemented with manual scanning, never std::regex: the regex engine costs
// tens of KB of flash on ESP32 for zero diagnostic benefit.
namespace redaction {

inline bool isHexDigitChar(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

inline bool isValueTerminator(char c) {
    return c == '\0' || c == ' ' || c == ',' || c == ';' || c == ')' ||
           c == ']' || c == '}' || c == '"' || c == '\'';
}

inline bool matchesKeyAt(const std::string& lower, size_t pos, const char* key, size_t keyLen) {
    if (pos + keyLen >= lower.size()) return false;
    if (lower.compare(pos, keyLen, key) != 0) return false;
    char sep = lower[pos + keyLen];
    return sep == '=' || sep == ':' || sep == '-';
}

inline std::string redactText(const std::string& input) {
    static const char* keys[] = {"password", "passwd", "secret", "token", "ssid"};
    std::string lower;
    lower.reserve(input.size());
    for (char c : input) {
        lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }

    std::string out;
    out.reserve(input.size());
    size_t i = 0;
    while (i < input.size()) {
        bool consumed = false;

        // Rule 1: sensitive key=value pairs.
        for (const char* key : keys) {
            size_t keyLen = strlen(key);
            if (matchesKeyAt(lower, i, key, keyLen)) {
                size_t end = i + keyLen + 1;  // skip key and separator
                while (end < input.size() && !isValueTerminator(input[end])) {
                    ++end;
                }
                if (end == i + keyLen + 1) continue;  // separator with empty value: not a secret
                out += "<redacted>";
                i = end;
                consumed = true;
                break;
            }
        }
        if (consumed) continue;

        // Rule 2: IPv4 literals — digit run, then exactly three ".digits" groups.
        if (std::isdigit(static_cast<unsigned char>(input[i]))) {
            size_t pos = i;
            int octets = 0;
            bool isIp = true;
            size_t octetDigits = 0;
            while (octets < 4) {
                octetDigits = 0;
                while (pos < input.size() && std::isdigit(static_cast<unsigned char>(input[pos]))) {
                    ++pos;
                    ++octetDigits;
                }
                if (octetDigits == 0 || octetDigits > 3) { isIp = false; break; }
                ++octets;
                if (octets < 4) {
                    if (pos >= input.size() || input[pos] != '.') { isIp = false; break; }
                    ++pos;
                }
            }
            if (isIp && isValueTerminator(pos < input.size() ? input[pos] : '\0') && octetDigits <= 3) {
                out += "<redacted>";
                i = pos;
                continue;
            }
        }

        // Rule 3: hex runs of 12+ characters.
        if (isHexDigitChar(input[i])) {
            size_t end = i;
            while (end < input.size() && isHexDigitChar(input[end])) {
                ++end;
            }
            if (end - i >= 12) {
                out += "<redacted>";
                i = end;
                continue;
            }
        }

        out += input[i];
        ++i;
    }
    return out;
}

}  // namespace redaction
