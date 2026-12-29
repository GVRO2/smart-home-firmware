#pragma once

#include <string>

#include "ota/IOtaSignatureVerifier.h"

// Verificador ECDSA P-256 (SECP256R1) + SHA-256 usando mbedTLS 2.28 nativo do
// core Arduino-ESP32 (SEC-12). A chave publica PEM deve permanecer viva enquanto
// o verificador existir.
class MbedTlsOtaSignatureVerifier final : public IOtaSignatureVerifier {
public:
    explicit MbedTlsOtaSignatureVerifier(const char* publicKeyPem);

    bool verify(const std::string& canonicalMessage,
                const std::string& signatureHex) override;

private:
    const char* publicKeyPem_;
};
