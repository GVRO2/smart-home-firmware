#pragma once

#include <cstdint>
#include <string>

#include "OtaVersion.h"

// Manifesto de artefato OTA (NDC-13): tudo que o device precisa para decidir
// se uma imagem oferecida merece ser baixada. A validação é conservadora —
// qualquer campo suspeito rejeita o trigger inteiro, porque o custo de um
// update errado é muito maior que o custo de adiar um update legítimo.
struct OtaManifest {
    std::string url;
    std::string version;     // semver-ish alvo, ex.: "0.2.0"
    std::string sha256;      // 64 chars hex, lowercase ou uppercase
    std::string target;      // deve bater com o target do device
    uint32_t sizeBytes = 0;  // tamanho esperado da imagem
};

struct OtaValidationResult {
    bool accepted = false;
    const char* reason = "unknown";
};

class OtaManifestValidator {
public:
    // currentVersion: versão em execução. maxImageBytes: capacidade da partição
    // OTA (o limite físico real, não um número inventado).
    OtaValidationResult validate(const OtaManifest& manifest,
                                 const std::string& deviceTarget,
                                 const std::string& currentVersion,
                                 uint32_t maxImageBytes) const {
        if (manifest.url.empty()) {
            return reject("empty_url");
        }
        // Somente HTTP(S) explicito — esquemas exóticos (file://, ftp://) sao
        // superficie de ataque sem nenhum caso de uso legitimo na LAN.
        if (manifest.url.rfind("http://", 0) != 0 && manifest.url.rfind("https://", 0) != 0) {
            return reject("url_scheme_not_allowed");
        }
        if (manifest.target.empty() || manifest.target != deviceTarget) {
            return reject("target_mismatch");
        }
        OtaVersion offered = OtaVersion::parse(manifest.version);
        if (!offered.valid) {
            return reject("version_malformed");
        }
        OtaVersion current = OtaVersion::parse(currentVersion);
        if (current.valid && offered.compareTo(current) <= 0) {
            // Anti-downgrade/anti-replay: versão igual ou mais antiga não é
            // update — é no-op na melhor hipótese e ataque de rollback na pior.
            return reject("version_not_newer");
        }
        if (!isHex64(manifest.sha256)) {
            return reject("sha256_malformed");
        }
        if (manifest.sizeBytes == 0) {
            return reject("size_missing");
        }
        if (manifest.sizeBytes > maxImageBytes) {
            return reject("image_too_large");
        }
        OtaValidationResult ok;
        ok.accepted = true;
        ok.reason = "accepted";
        return ok;
    }

private:
    static bool isHex64(const std::string& hex) {
        if (hex.size() != 64) {
            return false;
        }
        for (char c : hex) {
            bool digit = c >= '0' && c <= '9';
            bool lower = c >= 'a' && c <= 'f';
            bool upper = c >= 'A' && c <= 'F';
            if (!digit && !lower && !upper) {
                return false;
            }
        }
        return true;
    }

    static OtaValidationResult reject(const char* reason) {
        OtaValidationResult result;
        result.accepted = false;
        result.reason = reason;
        return result;
    }
};
