#pragma once

#include <string>

#include <ArduinoJson.h>

#include "OtaManifest.h"

// Parser do payload MQTT de trigger OTA (NDC-12). Mesma convenção do
// AudioCommandParser: payload inválido vira rejeição com reason estável para
// diagnóstico — nunca exceção, nunca crash por input remoto.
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
        if (payload.size() > 1024) {
            // O manifesto legítimo tem algumas centenas de bytes; um payload
            // grande demais é lixo ou ataque de memória — cortar cedo.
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
        result.accepted = true;
        result.reason = "parsed";
        return result;
    }
};
