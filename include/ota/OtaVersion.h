#pragma once

#include <cstdint>
#include <string>

// OtaVersion — comparador semver-ish "major.minor.patch" usado para a regra
// anti-downgrade do trigger OTA (NDC-12/13). Versões malformadas são tratadas
// como inválidas e nunca passam na validação — rejeição é a resposta segura.
struct OtaVersion {
    uint32_t major = 0;
    uint32_t minor = 0;
    uint32_t patch = 0;
    bool valid = false;

    static OtaVersion parse(const std::string& text) {
        OtaVersion version;
        if (text.empty()) {
            return version;
        }
        uint32_t parts[3] = {0, 0, 0};
        size_t start = 0;
        int index = 0;
        for (size_t i = 0; i <= text.size(); ++i) {
            if (i == text.size() || text[i] == '.') {
                if (index >= 3 || i == start) {
                    return version;  // parte vazia ou mais de 3 componentes
                }
                uint32_t value = 0;
                for (size_t j = start; j < i; ++j) {
                    if (text[j] < '0' || text[j] > '9') {
                        return version;  // caractere não numérico
                    }
                    value = value * 10 + static_cast<uint32_t>(text[j] - '0');
                    if (value > 1000000) {
                        return version;  // guarda contra overflow patológico
                    }
                }
                parts[index++] = value;
                start = i + 1;
            }
        }
        if (index != 3) {
            return version;  // exige exatamente major.minor.patch
        }
        version.major = parts[0];
        version.minor = parts[1];
        version.patch = parts[2];
        version.valid = true;
        return version;
    }

    // Ordem total: major, depois minor, depois patch.
    int compareTo(const OtaVersion& other) const {
        if (major != other.major) {
            return major < other.major ? -1 : 1;
        }
        if (minor != other.minor) {
            return minor < other.minor ? -1 : 1;
        }
        if (patch != other.patch) {
            return patch < other.patch ? -1 : 1;
        }
        return 0;
    }
};
