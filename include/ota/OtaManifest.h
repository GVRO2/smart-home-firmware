#pragma once

#include <cstdint>
#include <string>

#include "OtaVersion.h"

// Manifesto de artefato OTA (NDC-13 / SEC-12 / SEC-23): tudo que o device
// precisa para decidir se uma imagem oferecida merece ser baixada. A validacao
// e conservadora — qualquer campo suspeito rejeita o trigger inteiro, porque o
// custo de um update errado e muito maior que o custo de adiar um update legitimo.
struct OtaManifest {
    std::string url;
    std::string version;     // semver alvo, ex.: "0.2.0"
    std::string sha256;      // 64 chars hex, lowercase ou uppercase
    std::string target;      // deve bater com o target do device
    uint32_t sizeBytes = 0;  // tamanho esperado da imagem
    std::string keyId;       // 16 hex chars (prefixo SHA-256 da chave publica SPKI)
    std::string signature;   // assinatura ECDSA P-256 SHA-256 em ASN.1 DER hex (128..160 chars)
};

struct OtaValidationPolicy {
    bool requireHttps = true;
    bool requireSignature = true;
    std::string expectedKeyId;
};

struct OtaValidationResult {
    bool accepted = false;
    const char* reason = "unknown";
};

class OtaManifestValidator {
public:
    // currentVersion: versao em execucao. maxImageBytes: capacidade da particao
    // OTA (o limite fisico real, nao um numero inventado).
    OtaValidationResult validate(const OtaManifest& manifest,
                                 const std::string& deviceTarget,
                                 const std::string& currentVersion,
                                 uint32_t maxImageBytes,
                                 const OtaValidationPolicy& policy = OtaValidationPolicy()) const {
        if (manifest.url.empty()) {
            return reject("empty_url");
        }
        // SEC-23: em modo seguro somente HTTPS e aceito; HTTP so se policy
        // explicitar requireHttps=false. Esquemas exoticos sao sempre rejeitados.
        const bool isHttps = manifest.url.rfind("https://", 0) == 0;
        const bool isHttp = manifest.url.rfind("http://", 0) == 0;
        if (policy.requireHttps) {
            if (!isHttps) {
                return reject("url_scheme_not_allowed");
            }
        } else if (!isHttp && !isHttps) {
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
            // Anti-downgrade/anti-replay: versao igual ou mais antiga nao e
            // update — e no-op na melhor hipotese e ataque de rollback na pior.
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
        if (policy.requireSignature) {
            if (manifest.keyId.empty()) {
                return reject("key_id_missing");
            }
            if (!isHexLength(manifest.keyId, 16)) {
                return reject("key_id_malformed");
            }
            if (!policy.expectedKeyId.empty() &&
                toLowerAscii(manifest.keyId) != toLowerAscii(policy.expectedKeyId)) {
                return reject("key_id_mismatch");
            }
            if (manifest.signature.empty()) {
                return reject("signature_missing");
            }
            if (!isValidDerSignatureHex(manifest.signature)) {
                return reject("signature_malformed");
            }
        }
        OtaValidationResult ok;
        ok.accepted = true;
        ok.reason = "accepted";
        return ok;
    }

private:
    static std::string toLowerAscii(const std::string& input) {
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

    static bool isHexChar(char c) {
        return (c >= '0' && c <= '9') ||
               (c >= 'a' && c <= 'f') ||
               (c >= 'A' && c <= 'F');
    }

    static bool isHexLength(const std::string& hex, size_t expectedLen) {
        if (hex.size() != expectedLen) {
            return false;
        }
        for (char c : hex) {
            if (!isHexChar(c)) {
                return false;
            }
        }
        return true;
    }

    static bool isHex64(const std::string& hex) {
        return isHexLength(hex, 64);
    }

    static bool isValidDerSignatureHex(const std::string& hex) {
        if (hex.size() < 128 || hex.size() > 160 || (hex.size() % 2) != 0) {
            return false;
        }
        for (char c : hex) {
            if (!isHexChar(c)) {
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
