#pragma once

#include <cstdint>

#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/sha256.h>

#include "ota/IOtaUpdater.h"

// Implementacao ESP32 do download OTA (NDC-12 / SEC-23), streaming incremental
// sobre HTTPS obrigatorio com CA privada fixada e verificacao de nome do
// servico (mesmo quando a URL usa IP da LAN).
class Esp32OtaUpdater final : public IOtaUpdater {
public:
    Esp32OtaUpdater() = default;

    // Configura CA fixada e nome do servico esperado no certificado TLS.
    // Os ponteiros precisam viver enquanto o updater existir.
    void configureTls(const char* caCertPem, const char* serverName,
                      unsigned long handshakeTimeoutSeconds = 8);

    bool begin(const OtaManifest& manifest) override;
    StepResult step() override;
    void abort() override;

private:
    class PinnedNameSecureClient final : public WiFiClientSecure {
    public:
        void configure(const char* caCertPem, const char* serverName,
                       unsigned long handshakeTimeoutSeconds) {
            caCertPem_ = caCertPem;
            serverName_ = serverName;
            handshakeTimeoutSeconds_ = handshakeTimeoutSeconds;
        }

        bool isConfigured() const {
            return caCertPem_ != nullptr && caCertPem_[0] != '\0' &&
                   serverName_ != nullptr && serverName_[0] != '\0';
        }

        int connect(const char* host, uint16_t port) override {
            if (!isConfigured() || host == nullptr) {
                return 0;
            }
            setHandshakeTimeout(handshakeTimeoutSeconds_);
            IPAddress address;
            if (address.fromString(host)) {
                return WiFiClientSecure::connect(address, port, serverName_, caCertPem_, nullptr, nullptr);
            }
            setCACert(caCertPem_);
            return WiFiClientSecure::connect(host, port);
        }

        int connect(const char* host, uint16_t port, int32_t timeout) override {
            _timeout = timeout;
            return connect(host, port);
        }

    private:
        const char* caCertPem_ = nullptr;
        const char* serverName_ = nullptr;
        unsigned long handshakeTimeoutSeconds_ = 8;
    };

    enum class Phase : uint8_t { IDLE, STREAMING, DONE };

    StepResult finalizeHashAndUpdate();
    void teardown();

    // Fatia por step(): 2 KiB levam poucos milissegundos mesmo em Wi-Fi
    // modesto — o loop do device nunca percebe o download acontecendo.
    static constexpr size_t kChunkBytes = 2048;
    // Sem bytes novos por este tempo = servidor travado ou rede morta.
    static constexpr uint32_t kStallTimeoutMs = 10000;
    static constexpr int kHttpTimeoutMs = 5000;

    Phase phase_ = Phase::IDLE;
    OtaManifest manifest_;
    uint32_t written_ = 0;
    uint32_t lastProgressAtMs_ = 0;

    PinnedNameSecureClient secureClient_;
    HTTPClient http_;
    WiFiClient* stream_ = nullptr;  // emprestado do http_, nunca deletar
    mbedtls_sha256_context sha_;
    bool shaInitialized_ = false;
};
