#include "Esp32OtaUpdater.h"

#include <Arduino.h>
#include <Update.h>

void Esp32OtaUpdater::configureTls(const char* caCertPem, const char* serverName,
                                   unsigned long handshakeTimeoutSeconds) {
    secureClient_.configure(caCertPem, serverName, handshakeTimeoutSeconds);
}

bool Esp32OtaUpdater::begin(const OtaManifest& manifest) {
    teardown();  // limpa qualquer tentativa anterior
    manifest_ = manifest;
    written_ = 0;

    // SEC-23: fail-closed — somente HTTPS com CA fixada e nome validado.
    if (manifest.url.rfind("https://", 0) != 0 || !secureClient_.isConfigured()) {
        return false;
    }

    http_.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);  // bloqueia downgrade HTTPS -> HTTP
    if (!http_.begin(secureClient_, manifest.url.c_str())) {
        return false;
    }
    http_.setTimeout(kHttpTimeoutMs);
    int code = http_.GET();
    if (code != HTTP_CODE_OK) {
        http_.end();
        secureClient_.stop();
        return false;
    }
    if (!Update.begin(manifest.sizeBytes, U_FLASH)) {
        http_.end();
        secureClient_.stop();
        return false;
    }
    stream_ = http_.getStreamPtr();
    mbedtls_sha256_init(&sha_);
    mbedtls_sha256_starts_ret(&sha_, 0);
    shaInitialized_ = true;
    lastProgressAtMs_ = millis();
    phase_ = Phase::STREAMING;
    return true;
}

IOtaUpdater::StepResult Esp32OtaUpdater::step() {
    if (phase_ != Phase::STREAMING) {
        return StepResult::FAILED_PERMANENT;
    }

    uint32_t now = millis();
    if (now - lastProgressAtMs_ > kStallTimeoutMs) {
        return StepResult::FAILED_TRANSIENT;
    }

    if (!stream_ || !stream_->connected()) {
        return written_ >= manifest_.sizeBytes ? finalizeHashAndUpdate()
                                               : StepResult::FAILED_TRANSIENT;
    }

    size_t available = stream_->available();
    if (available == 0) {
        return StepResult::IN_PROGRESS;
    }

    uint8_t buffer[kChunkBytes];
    size_t toRead = available < kChunkBytes ? available : kChunkBytes;
    uint32_t remaining = manifest_.sizeBytes - written_;
    if (toRead > remaining) {
        toRead = remaining;
    }
    if (toRead == 0) {
        return finalizeHashAndUpdate();
    }

    int read = stream_->readBytes(buffer, toRead);
    if (read <= 0) {
        return StepResult::FAILED_TRANSIENT;
    }
    mbedtls_sha256_update_ret(&sha_, buffer, static_cast<size_t>(read));
    if (Update.write(buffer, static_cast<size_t>(read)) != static_cast<size_t>(read)) {
        return StepResult::FAILED_PERMANENT;
    }
    written_ += static_cast<uint32_t>(read);
    lastProgressAtMs_ = now;

    if (written_ >= manifest_.sizeBytes) {
        return finalizeHashAndUpdate();
    }
    return StepResult::IN_PROGRESS;
}

IOtaUpdater::StepResult Esp32OtaUpdater::finalizeHashAndUpdate() {
    uint8_t hash[32];
    mbedtls_sha256_finish_ret(&sha_, hash);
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
        return StepResult::FAILED_PERMANENT;
    }
    if (!Update.end(true)) {
        return StepResult::FAILED_PERMANENT;
    }
    phase_ = Phase::DONE;
    return StepResult::COMPLETE_OK;
}

void Esp32OtaUpdater::abort() {
    teardown();
}

void Esp32OtaUpdater::teardown() {
    if (phase_ == Phase::STREAMING) {
        Update.abort();
    }
    if (shaInitialized_) {
        mbedtls_sha256_free(&sha_);
        shaInitialized_ = false;
    }
    http_.end();
    secureClient_.stop();
    stream_ = nullptr;
    phase_ = Phase::IDLE;
    written_ = 0;
}
