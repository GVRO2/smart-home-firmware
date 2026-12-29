#pragma once

#include <string>

// Porta de verificacao de assinatura de manifesto OTA (SEC-12).
// A implementacao ESP32 usa ECDSA P-256 (SHA-256) via mbedTLS; testes nativos
// usam stub/spy.
class IOtaSignatureVerifier {
public:
    virtual ~IOtaSignatureVerifier() = default;

    // Retorna true somente se signatureHex (ASN.1 DER em hex) for uma
    // assinatura ECDSA P-256 SHA-256 valida sobre canonicalMessage.
    virtual bool verify(const std::string& canonicalMessage,
                        const std::string& signatureHex) = 0;
};
