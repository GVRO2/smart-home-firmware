#pragma once

#include <Arduino.h>
#include "KnownWifiNetworkProvider.h"
#include "connectivity/WifiSignalPolicy.h"

class WiFiConnection {
public:
    WiFiConnection(KnownWifiNetworkProvider& networkProvider);

    void connect();
    // roamAllowed=false durante audio/OTA: nunca trocar de rede no meio deles.
    void ensureConnected(bool roamAllowed = true);
    bool isConnected() const;
    String getLocalIpAddress();
    String getSubnetMask();
    // Media movel do RSSI e contagem de trocas de rede (LinkV1).
    const connectivity::WeakSignalRoamer& signal() const { return roamer_; }

private:
    void connectInternal();
    bool connectToBestKnownWifi();
    bool tryConnectToNetwork(const KnownWifiNetwork& network);
    struct NetworkCandidate {
        KnownWifiNetwork network;
        int rssi;
    };
    int scanKnownCandidates(NetworkCandidate* out, int maxCount);
    void roamIfBetterNetwork(unsigned long now);

    KnownWifiNetworkProvider& networkProvider_;
    unsigned long lastConnectAttemptAt_;
    unsigned long lastScanAttemptAt_;
    connectivity::WeakSignalRoamer roamer_;
};
