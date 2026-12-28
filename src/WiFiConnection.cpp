#include "WiFiConnection.h"

#include <WiFi.h>

namespace {
constexpr unsigned long WIFI_RETRY_INTERVAL_MS = 10000;
constexpr unsigned long WIFI_SCAN_INTERVAL_MS = 30000;
constexpr unsigned long WIFI_CONNECT_TIMEOUT_MS = 6000;
constexpr unsigned long WIFI_CONNECT_POLL_MS = 250;
constexpr int WIFI_SCAN_NETWORKS_MAX = 10;
}

WiFiConnection::WiFiConnection(KnownWifiNetworkProvider& networkProvider)
    : networkProvider_(networkProvider), lastConnectAttemptAt_(0), lastScanAttemptAt_(0) {}

void WiFiConnection::connect() {
    connectInternal();
}

void WiFiConnection::ensureConnected(bool roamAllowed) {
    unsigned long now = millis();
    if (isConnected()) {
        if (roamer_.observe(true, WiFi.RSSI(), static_cast<uint32_t>(now), roamAllowed)) {
            roamIfBetterNetwork(now);
        }
        return;
    }
    roamer_.observe(false, 0, static_cast<uint32_t>(now), roamAllowed);

    if (lastConnectAttemptAt_ != 0 && now - lastConnectAttemptAt_ < WIFI_RETRY_INTERVAL_MS) {
        return;
    }

    connectInternal();
}

bool WiFiConnection::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}

String WiFiConnection::getLocalIpAddress() {
    if (!isConnected()) {
        return "";
    }

    IPAddress ip = WiFi.localIP();
    String ipString = ip.toString();

    if (ipString == "0.0.0.0" || ipString.isEmpty()) {
        return "";
    }

    return ipString;
}

String WiFiConnection::getSubnetMask() {
    if (!isConnected()) {
        return "";
    }

    IPAddress mask = WiFi.subnetMask();
    String maskString = mask.toString();

    if (maskString == "0.0.0.0" || maskString.isEmpty()) {
        return "";
    }

    return maskString;
}

void WiFiConnection::connectInternal() {
    lastConnectAttemptAt_ = millis();

    if (isConnected()) {
        return;
    }

    Serial.println("[WIFI] WIFI_SCAN_STARTED");
    bool connected = connectToBestKnownWifi();

    if (connected) {
        WiFi.setSleep(false);
        Serial.print("[WIFI] WIFI_CONNECTED ssid=");
        Serial.print(WiFi.SSID());
        Serial.print(" ip=");
        Serial.print(WiFi.localIP());
        Serial.print(" rssi=");
        Serial.print(WiFi.RSSI());
        Serial.println("dBm");
    } else {
        Serial.println("[WIFI] WIFI_CONNECTION_FAILED");
    }
}

bool WiFiConnection::connectToBestKnownWifi() {
    int networkCount = networkProvider_.getNetworkCount();
    if (networkCount == 0) {
        Serial.println("[WIFI] WIFI_NO_KNOWN_NETWORK_AVAILABLE");
        return false;
    }

    unsigned long now = millis();
    if (lastScanAttemptAt_ != 0 && now - lastScanAttemptAt_ < WIFI_SCAN_INTERVAL_MS) {
        Serial.println("[WIFI] scan_skipped reason=recent_scan");
    } else {
        NetworkCandidate candidates[WIFI_SCAN_NETWORKS_MAX];
        const int candidateCount = scanKnownCandidates(candidates, WIFI_SCAN_NETWORKS_MAX);
        if (candidateCount == 0) {
            Serial.println("[WIFI] WIFI_NO_KNOWN_NETWORK_AVAILABLE");
            return false;
        }

        for (int i = 0; i < candidateCount; ++i) {
            Serial.print("[WIFI] WIFI_CONNECTING ssid=");
            Serial.print(candidates[i].network.ssid);
            Serial.print(" priority=");
            Serial.print(candidates[i].network.priority);
            Serial.print(" rssi=");
            Serial.print(candidates[i].rssi);
            Serial.println("dBm");

            if (tryConnectToNetwork(candidates[i].network)) {
                return true;
            }

            Serial.print("[WIFI] connect_failed ssid=");
            Serial.println(candidates[i].network.ssid);
        }

        return false;
    }

    for (int i = 0; i < networkCount; ++i) {
        KnownWifiNetwork network = networkProvider_.getNetwork(i);
        Serial.print("[WIFI] WIFI_CONNECTING ssid=");
        Serial.print(network.ssid);
        Serial.print(" priority=");
        Serial.println(network.priority);

        if (tryConnectToNetwork(network)) {
            return true;
        }

        Serial.print("[WIFI] connect_failed ssid=");
        Serial.println(network.ssid);
    }

    return false;
}

int WiFiConnection::scanKnownCandidates(NetworkCandidate* out, int maxCount) {
    lastScanAttemptAt_ = millis();
    int n = WiFi.scanNetworks();
    Serial.print("[WIFI] scan_found=");
    Serial.println(n);
    if (n <= 0) {
        WiFi.scanDelete();
        return 0;
    }
    // Percorre TODOS os resultados: com o corte antigo em 10, uma rede conhecida
    // que viesse em 11o lugar no scan nunca era considerada.
    const int networkCount = networkProvider_.getNetworkCount();
    int count = 0;
    for (int i = 0; i < n && count < maxCount; ++i) {
        String ssid = WiFi.SSID(i);
        int rssi = WiFi.RSSI(i);
        for (int j = 0; j < networkCount; ++j) {
            KnownWifiNetwork known = networkProvider_.getNetwork(j);
            if (ssid == known.ssid) {
                Serial.print("[WIFI] WIFI_KNOWN_NETWORK_FOUND ssid=");
                Serial.print(known.ssid);
                Serial.print(" priority=");
                Serial.print(known.priority);
                Serial.print(" rssi=");
                Serial.print(rssi);
                Serial.println("dBm");
                out[count].network = known;
                out[count].rssi = rssi;
                count++;
                break;
            }
        }
    }
    WiFi.scanDelete();
    // Sinal utilizavel antes de prioridade (connectivity/WifiSignalPolicy.h).
    for (int i = 0; i < count - 1; ++i) {
        for (int j = i + 1; j < count; ++j) {
            if (connectivity::wifiCandidateBefore(out[j].network.priority, out[j].rssi,
                                                  out[i].network.priority, out[i].rssi)) {
                NetworkCandidate temp = out[i];
                out[i] = out[j];
                out[j] = temp;
            }
        }
    }
    return count;
}

void WiFiConnection::roamIfBetterNetwork(unsigned long now) {
    roamer_.noteRoamAttempt(static_cast<uint32_t>(now));
    const String current = WiFi.SSID();
    const int averageRssi = static_cast<int>(roamer_.averageRssi());
    Serial.printf("[WIFI] weak_signal ssid=%s avgRssi=%ddBm scanning_for_better=true\n", current.c_str(), averageRssi);
    NetworkCandidate candidates[WIFI_SCAN_NETWORKS_MAX];
    const int count = scanKnownCandidates(candidates, WIFI_SCAN_NETWORKS_MAX);
    for (int i = 0; i < count; ++i) {
        if (current == candidates[i].network.ssid) continue;
        // So troca por rede utilizavel e claramente melhor; senao fica onde esta.
        if (!connectivity::wifiRssiUsable(candidates[i].rssi) || candidates[i].rssi < averageRssi + 8) break;
        Serial.printf("[WIFI] roam from=%s to=%s rssi=%ddBm\n", current.c_str(), candidates[i].network.ssid, candidates[i].rssi);
        WiFi.disconnect();
        if (tryConnectToNetwork(candidates[i].network)) {
            WiFi.setSleep(false);
            Serial.print("[WIFI] WIFI_CONNECTED ssid=");
            Serial.print(WiFi.SSID());
            Serial.print(" ip=");
            Serial.print(WiFi.localIP());
            Serial.print(" rssi=");
            Serial.print(WiFi.RSSI());
            Serial.println("dBm");
            return;
        }
        Serial.printf("[WIFI] roam_failed to=%s reconnecting\n", candidates[i].network.ssid);
        connectInternal();
        return;
    }
    Serial.println("[WIFI] roam=skipped reason=no_better_network");
}

bool WiFiConnection::tryConnectToNetwork(const KnownWifiNetwork& network) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(network.ssid, network.password);

    unsigned long startAt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAt < WIFI_CONNECT_TIMEOUT_MS) {
        delay(WIFI_CONNECT_POLL_MS);
    }

    return isConnected();
}
