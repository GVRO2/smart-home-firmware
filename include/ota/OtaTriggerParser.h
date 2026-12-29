#pragma once

#include <string>

#include <ArduinoJson.h>

#include "OtaManifest.h"

// Parser do payload MQTT de trigger OTA (NDC-12 / SEC-12). Mesma convencao do
// AudioCommandParser: payload invalido vira rejeicao com reason estavel para
// diagnostico — nunca excecao, nunca crash por input remoto.
struct OtaTriggerParseResult {
    bool accepted = false;
    const char* reason = "unknown";
    OtaManifest manifest;
};

class OtaTriggerParser {
public:
    OtaTriggerParseResult parse(const std::string& payload) const {
        OtaTriggerParseResult result;
        if (payload.empty()) {
            result.reason = "empty_payload";
            return result;
        }
        if (payload.size() > 1536) {
            // O manifesto assinado legitimo tem ~460-550 bytes; 1536 ainda
            // corta lixo ou ataque de memoria cedo.
            result.reason = "payload_too_large";
            return result;
        }
        JsonDocument document;
        DeserializationError error = deserializeJson(document, payload);
        if (error) {
            result.reason = "json_invalid";
            return result;
        }
        result.manifest.url = document["url"] | "";
        result.manifest.version = document["version"] | "";
        result.manifest.sha256 = document["sha256"] | "";
        result.manifest.target = document["target"] | "";
        result.manifest.sizeBytes = document["sizeBytes"] | 0U;
        result.manifest.keyId = document["keyId"] | "";
        result.manifest.signature = document["signature"] | "";
        result.accepted = true;
        result.reason = "parsed";
        return result;
    }
};
