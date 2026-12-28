#pragma once

#include <ArduinoJson.h>

#include <cmath>
#include <cstdint>
#include <string>

#include "IMqttClient.h"
#include "connectivity/ConnectivityEnvelope.h"
#include "connectivity/WifiSignalPolicy.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"

// LinkV1: qualidade do enlace Wi-Fi em home/{room}/{device}/link, envelope v2.0.
// Existe para o Home Assistant enxergar o sinal (o heartbeat e negado ao HA por
// ACL de proposito). Resumo a cada 60 s; a primeira publicacao sai logo que o
// MQTT conecta. Nao publica SSID nem BSSID: so numeros do proprio enlace.
// QoS 0, sem retain.
namespace connectivity {

constexpr uint32_t kLinkSummaryPeriodMs = 60000;

struct LinkSnapshot {
    int rssiDbm = 0;
    const WeakSignalRoamer* roamer = nullptr;
};

class LinkReporter {
public:
    LinkReporter(const DeviceIdentity& device, const FirmwareIdentity& firmware, BootIdentity& boot)
        : device_(device), firmware_(firmware), boot_(boot) {}

    bool loop(uint32_t nowMs, IMqttClient& client, const LinkSnapshot& link, bool timeSynchronized) {
        if (!client.connected()) {
            // Proxima conexao publica de imediato: o HA ve o sinal logo apos a volta.
            everPublished_ = false;
            return false;
        }
        if (everPublished_ && nowMs - lastPublishMs_ < kLinkSummaryPeriodMs) return false;

        JsonDocument doc;
        writeEnvelope(doc, device_, firmware_, boot_, nowMs, true, timeSynchronized);
        doc["rssiDbm"] = link.rssiDbm;
        doc["usable"] = wifiRssiUsable(link.rssiDbm);
        if (link.roamer != nullptr) {
            if (link.roamer->hasAverage()) {
                doc["rssiAvgDbm"] = static_cast<int>(std::lround(link.roamer->averageRssi()));
            }
            doc["weak"] = link.roamer->weak();
            doc["roamAttempts"] = link.roamer->roamAttempts();
        }

        std::string payload;
        serializeJson(doc, payload);
        const std::string topic = topicPrefixFor(device_) + "link";
        if (!client.publish(topic.c_str(), payload.c_str())) return false;

        lastPublishMs_ = nowMs;
        everPublished_ = true;
        return true;
    }

private:
    const DeviceIdentity& device_;
    const FirmwareIdentity& firmware_;
    BootIdentity& boot_;
    uint32_t lastPublishMs_ = 0;
    bool everPublished_ = false;
};

}  // namespace connectivity
