#include "MbedTlsOtaSignatureVerifier.h"

#include <cstdint>
#include <cstring>

#include <mbedtls/ecp.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>

#include "ota/OtaSigningCanonical.h"

MbedTlsOtaSignatureVerifier::MbedTlsOtaSignatureVerifier(const char* publicKeyPem)
    : publicKeyPem_(publicKeyPem) {}

bool MbedTlsOtaSignatureVerifier::verify(const std::string& canonicalMessage,
                                          const std::string& signatureHex) {
    if (publicKeyPem_ == nullptr || publicKeyPem_[0] == '\0') {
        return false;
    }

    uint8_t sigDer[ota_signing::kMaxDerSignatureBytes];
    size_t sigDerLen = 0;
    if (!ota_signing::decodeHexBytes(signatureHex, sigDer, sizeof(sigDer), sigDerLen)) {
        return false;
    }
    if (sigDerLen < ota_signing::kMinDerSignatureBytes) {
        return false;
    }

    uint8_t digest[32];
    if (mbedtls_sha256_ret(reinterpret_cast<const unsigned char*>(canonicalMessage.data()),
                           canonicalMessage.size(), digest, 0) != 0) {
        return false;
    }

    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);

    bool valid = false;
    const size_t keyPemLen = std::strlen(publicKeyPem_) + 1;  // mbedTLS exige o NUL final para PEM
    if (mbedtls_pk_parse_public_key(
            &pk, reinterpret_cast<const unsigned char*>(publicKeyPem_), keyPemLen) == 0) {
        const mbedtls_pk_type_t pkType = mbedtls_pk_get_type(&pk);
        if (pkType == MBEDTLS_PK_ECKEY || pkType == MBEDTLS_PK_ECDSA) {
            const mbedtls_ecp_keypair* ec = mbedtls_pk_ec(pk);
            if (ec != nullptr && ec->grp.id == MBEDTLS_ECP_DP_SECP256R1) {
                valid = (mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256,
                                           digest, sizeof(digest),
                                           sigDer, sigDerLen) == 0);
            }
        }
    }

    mbedtls_pk_free(&pk);
    return valid;
}
