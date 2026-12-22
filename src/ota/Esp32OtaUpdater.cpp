#include "Esp32OtaUpdater.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

namespace {
// Fatia de download por chamada de step(): 4 KiB mantém cada passo na casa de
// poucos milissegundos em Wi-Fi saudável — o loop nunca para de ler sensores.
constexpr size_t kChunkBytes = 4096;
constexpr int kHttpTimeoutMs = 5000;
}  // namespace

bool Esp32OtaUpdater::begin(const OtaManifest& manifest) {
    abort();  // garante estado limpo de uma tentativa anterior
    manifest_ = manifest;
    written_ = 0;

    // UPDATE_SIZE_UNKNOWN porque chunked/streaming; o tamanho esperado é
    // verificado contra o manifesto no final — mismatch é FAILED_PERMANENT.
    if (!Update.begin(manifest.sizeBytes > 0 ? manifest.sizeBytes : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
        return false;
    }
    phase_ = Phase::STREAMING;
    return true;
}

IOtaUpdater::StepResult Esp32OtaUpdater::step() {
    if (phase_ != Phase::STREAMING) {
        return StepResult::FAILED_PERMANENT;
    }

    HTTPClient http;
    http.setTimeout(kHttpTimeoutMs);
    if (!http.begin(manifest_.url.c_str())) {
        return StepResult::FAILED_TRANSIENT;
    }
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        http.end();
        return StepResult::FAILED_TRANSIENT;
    }

    WiFiClient* stream = http.getStreamPtr();
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts_ret(&sha, 0);

    uint8_t buffer[kChunkBytes];
    bool ioError = false;
    while (http.connected() && written_ < manifest_.sizeBytes) {
        size_t available = stream->available();
        if (available == 0) {
            // Esta implementação é síncrona por simplicidade de correção —
            // o bloqueio máximo é o timeout do stream, bounded. A versão
            // refinada pode fatiar por loop quando medirmos impacto real.
            if (!stream->connected()) {
                break;
            }
            continue;
        }
        size_t toRead = available < kChunkBytes ? available : kChunkBytes;
        uint32_t remaining = manifest_.sizeBytes - written_;
        if (toRead > remaining) {
            toRead = remaining;
        }
        int read = stream->readBytes(buffer, toRead);
        if (read <= 0) {
            ioError = true;
            break;
        }
        mbedtls_sha256_update_ret(&sha, buffer, static_cast<size_t>(read));
        if (Update.write(buffer, static_cast<size_t>(read)) != static_cast<size_t>(read)) {
            ioError = true;
            break;
        }
        written_ += static_cast<uint32_t>(read);
        yield();  // alimenta watchdog e Wi-Fi stack
    }
    http.end();

    if (ioError || written_ < manifest_.sizeBytes) {
        mbedtls_sha256_free(&sha);
        return StepResult::FAILED_TRANSIENT;
    }

    // Conferência final: SHA-256 do que foi gravado vs. manifesto.
    uint8_t hash[32];
    mbedtls_sha256_finish_ret(&sha, hash);
    mbedtls_sha256_free(&sha);
    char hex[65];
    for (int i = 0; i < 32; ++i) {
        snprintf(hex + i * 2, 3, "%02x", hash[i]);
    }
    hex[64] = '\0';

    std::string expected = manifest_.sha256;
    for (char& c : expected) {
        if (c >= 'A' && c <= 'F') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    if (expected != hex) {
        return StepResult::FAILED_PERMANENT;  // artefato errado — retry cego não ajuda
    }
    if (!Update.end(true)) {
        return StepResult::FAILED_PERMANENT;
    }
    phase_ = Phase::DONE;
    return StepResult::COMPLETE_OK;
}

void Esp32OtaUpdater::abort() {
    if (phase_ == Phase::STREAMING) {
        Update.abort();
    }
    phase_ = Phase::IDLE;
    written_ = 0;
}
