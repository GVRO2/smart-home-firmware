#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <string>

#include "display/HouseMood.h"

// DisplayCommandV1 em home/{room}/{device}/display/command (escrito so pelo
// usuario homeassistant, por ACL). Exemplo:
//   {"commandId":"porta-1","mood":"alert","label":"PORTA ABERTA","durationSeconds":600}
// mood: happy | concerned | alert | clear. label: opcional, ate 16 caracteres
// ASCII imprimiveis (a fonte do OLED nao tem acentos). durationSeconds: 5..1800,
// padrao 60. Qualquer outra coisa e rejeitada com um motivo, sem mudar o rosto.
struct DisplayCommand {
    std::string commandId;
    HouseMood mood = HouseMood::None;
    std::string label;
    uint32_t durationMs = kHouseMoodDefaultDurationMs;
};

struct DisplayCommandParseResult {
    bool ok = false;
    const char* reason = "";
    DisplayCommand command;
};

inline bool parseHouseMood(const char* text, HouseMood& out) {
    if (text == nullptr) return false;
    const std::string value(text);
    if (value == "happy") { out = HouseMood::Happy; return true; }
    if (value == "concerned") { out = HouseMood::Concerned; return true; }
    if (value == "alert") { out = HouseMood::Alert; return true; }
    if (value == "clear") { out = HouseMood::None; return true; }
    return false;
}

inline bool displayLabelValid(const std::string& label) {
    if (label.size() > kHouseMoodLabelMax) return false;
    for (const char c : label) {
        if (c < 0x20 || c > 0x7E) return false;
    }
    return true;
}

inline DisplayCommandParseResult parseDisplayCommand(const std::string& payload) {
    DisplayCommandParseResult result;
    if (payload.empty() || payload.size() > 512) {
        result.reason = "payload_size";
        return result;
    }
    JsonDocument doc;
    if (deserializeJson(doc, payload.c_str())) {
        result.reason = "invalid_json";
        return result;
    }
    if (!doc.is<JsonObject>()) {
        result.reason = "not_an_object";
        return result;
    }
    const char* moodText = doc["mood"] | static_cast<const char*>(nullptr);
    if (!parseHouseMood(moodText, result.command.mood)) {
        result.reason = "mood_invalid";
        return result;
    }
    result.command.commandId = std::string(doc["commandId"] | "");
    if (result.command.commandId.size() > 64) {
        result.reason = "command_id_too_long";
        return result;
    }
    const std::string label(doc["label"] | "");
    if (!displayLabelValid(label)) {
        result.reason = "label_invalid";
        return result;
    }
    result.command.label = label;
    if (!doc["durationSeconds"].isNull()) {
        if (!doc["durationSeconds"].is<int>()) {
            result.reason = "duration_invalid";
            return result;
        }
        const int seconds = doc["durationSeconds"].as<int>();
        const int64_t ms = static_cast<int64_t>(seconds) * 1000;
        if (ms < kHouseMoodMinDurationMs || ms > kHouseMoodMaxDurationMs) {
            result.reason = "duration_out_of_range";
            return result;
        }
        result.command.durationMs = static_cast<uint32_t>(ms);
    }
    result.ok = true;
    result.reason = "ok";
    return result;
}
