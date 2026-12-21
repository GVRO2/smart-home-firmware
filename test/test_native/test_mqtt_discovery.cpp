#include <unity.h>

#include <set>
#include <string>
#include <vector>

#include "MqttBrokerDiscovery.h"
#include "../../src/MqttBrokerDiscovery.cpp"

namespace {

class FakeBrokerProber final : public IMqttBrokerProber {
public:
    std::set<std::string> activeBrokers;
    std::vector<std::string> probedIps;
    int batchCalls = 0;
    size_t maxObservedBatchSize = 0;

    void probeBatch(
        uint8_t a,
        uint8_t b,
        uint8_t c,
        const uint8_t* hostOctets,
        size_t count,
        int port,
        std::vector<std::string>& matchedBrokers
    ) override {
        (void)port;
        ++batchCalls;
        if (count > maxObservedBatchSize) {
            maxObservedBatchSize = count;
        }
        for (size_t i = 0; i < count; ++i) {
            std::string ip = formatIpv4Address(a, b, c, hostOctets[i]);
            probedIps.push_back(ip);
            if (activeBrokers.count(ip) > 0) {
                matchedBrokers.push_back(ip);
            }
        }
    }
};

class FakeBrokerHostStore final : public IMqttBrokerHostStore {
public:
    std::string storedHost;
    int saveCalls = 0;

    std::string loadLastBrokerHost() override {
        return storedHost;
    }

    void saveLastBrokerHost(const std::string& host) override {
        ++saveCalls;
        storedHost = host;
    }
};

class FakeEndpointConnector final : public IMqttEndpointConnector {
public:
    std::set<std::string> reachableAuthenticatedHosts;
    std::vector<std::string> attemptedHosts;
    bool connected = false;
    std::string connectedHost;

    bool isConnected() override {
        return connected;
    }

    bool tryConnectEndpoint(const char* host, int port) override {
        (void)port;
        std::string h = host != nullptr ? host : "";
        attemptedHosts.push_back(h);
        if (reachableAuthenticatedHosts.count(h) > 0) {
            connected = true;
            connectedHost = h;
            return true;
        }
        connected = false;
        return false;
    }
};

}  // namespace

void shouldBuildAnonymousMqttProbeWithoutCredentials() {
    uint8_t packet[40] = {};
    size_t len = buildAnonymousMqttProbePacket("esp32-probe", packet, sizeof(packet));

    TEST_ASSERT_EQUAL_UINT(25, static_cast<unsigned>(len));
    TEST_ASSERT_EQUAL_HEX8(0x10, packet[0]);  // CONNECT
    TEST_ASSERT_EQUAL_HEX8(23, packet[1]);    // Remaining length
    TEST_ASSERT_EQUAL_HEX8('M', packet[4]);
    TEST_ASSERT_EQUAL_HEX8('Q', packet[5]);
    TEST_ASSERT_EQUAL_HEX8('T', packet[6]);
    TEST_ASSERT_EQUAL_HEX8('T', packet[7]);
    TEST_ASSERT_EQUAL_HEX8(0x04, packet[8]);  // MQTT 3.1.1
    // Flags MUST be 0x02 (CleanSession only; username bit 7 and password bit 6 MUST be 0).
    TEST_ASSERT_EQUAL_HEX8(0x02, packet[9]);
    TEST_ASSERT_EQUAL_HEX8(0x00, packet[12]);
    TEST_ASSERT_EQUAL_HEX8(11, packet[13]);   // strlen("esp32-probe")

    TEST_ASSERT_EQUAL_UINT(0, static_cast<unsigned>(buildAnonymousMqttProbePacket("", packet, sizeof(packet))));
    TEST_ASSERT_EQUAL_UINT(0, static_cast<unsigned>(buildAnonymousMqttProbePacket("esp32-probe", packet, 10)));
}

void shouldAcceptValidMqttProbeConnackAndRejectNonMqttBytes() {
    uint8_t code = 0xFF;

    // Live Mosquitto 2.1.2 with allow_anonymous=false responds 20 02 00 05.
    const uint8_t mosquittoAuthRequired[4] = {0x20, 0x02, 0x00, 0x05};
    TEST_ASSERT_TRUE(parseMqttProbeConnack(mosquittoAuthRequired, sizeof(mosquittoAuthRequired), code));
    TEST_ASSERT_EQUAL_HEX8(0x05, code);

    const uint8_t anonymousAccepted[4] = {0x20, 0x02, 0x00, 0x00};
    TEST_ASSERT_TRUE(parseMqttProbeConnack(anonymousAccepted, sizeof(anonymousAccepted), code));
    TEST_ASSERT_EQUAL_HEX8(0x00, code);

    const uint8_t httpBanner[4] = {'H', 'T', 'T', 'P'};
    TEST_ASSERT_FALSE(parseMqttProbeConnack(httpBanner, sizeof(httpBanner), code));

    const uint8_t invalidReservedAckFlag[4] = {0x20, 0x02, 0x02, 0x00};
    TEST_ASSERT_FALSE(parseMqttProbeConnack(invalidReservedAckFlag, sizeof(invalidReservedAckFlag), code));

    const uint8_t invalidReturnCode[4] = {0x20, 0x02, 0x00, 0x06};
    TEST_ASSERT_FALSE(parseMqttProbeConnack(invalidReturnCode, sizeof(invalidReturnCode), code));

    TEST_ASSERT_FALSE(parseMqttProbeConnack(mosquittoAuthRequired, 3, code));
}

void shouldValidatePrivateSlash24SubnetsAndRejectPublicOrWideMasks() {
    TEST_ASSERT_TRUE(isSameSubnetIpv4("192.168.1.7", "192.168.1.4", "255.255.255.0"));
    TEST_ASSERT_TRUE(isSameSubnetIpv4("10.0.0.15", "10.0.0.2", "255.255.255.0"));
    TEST_ASSERT_TRUE(isSameSubnetIpv4("172.16.5.10", "172.16.5.20", "255.255.255.128"));

    // Broadcast, network address, different /24, non-RFC1918 IP, wide /16 mask, malformed octal-like IP
    const std::string publicIpA = formatIpv4Address(8, 8, 8, 7);
    const std::string publicIpB = formatIpv4Address(8, 8, 8, 4);
    TEST_ASSERT_FALSE(isSameSubnetIpv4("192.168.1.7", "192.168.1.0", "255.255.255.0"));
    TEST_ASSERT_FALSE(isSameSubnetIpv4("192.168.1.7", "192.168.1.255", "255.255.255.0"));
    TEST_ASSERT_FALSE(isSameSubnetIpv4("192.168.1.7", "192.168.2.4", "255.255.255.0"));
    TEST_ASSERT_FALSE(isSameSubnetIpv4(publicIpA.c_str(), publicIpB.c_str(), "255.255.255.0"));
    TEST_ASSERT_FALSE(isSameSubnetIpv4("192.168.1.7", "192.168.1.4", "255.255.0.0"));
    TEST_ASSERT_FALSE(isSameSubnetIpv4("192.168.1.7", "192.168.01.4", "255.255.255.0"));
}

void shouldScanSlash24InBatchesSkipSelfIpAndResolveSingleBroker() {
    FakeBrokerProber prober;
    prober.activeBrokers.insert("192.168.1.4");

    MqttSubnetScanner scanner(6);
    TEST_ASSERT_TRUE(scanner.start("192.168.1.7", "255.255.255.0", 1883));

    int steps = 0;
    while (scanner.status() == MqttDiscoveryStatus::Scanning && steps < 100) {
        scanner.step(prober);
        ++steps;
    }

    TEST_ASSERT_EQUAL((int)MqttDiscoveryStatus::Resolved, (int)scanner.status());
    TEST_ASSERT_EQUAL_STRING("192.168.1.4", scanner.resolvedHost().c_str());
    TEST_ASSERT_EQUAL_UINT(253, static_cast<unsigned>(prober.probedIps.size()));
    TEST_ASSERT_TRUE(prober.maxObservedBatchSize <= 6);
    TEST_ASSERT_TRUE(steps > 40);  // Incremental across loop() ticks, never single-step blocking

    for (const std::string& ip : prober.probedIps) {
        TEST_ASSERT_NOT_EQUAL(0, ip.compare("192.168.1.7"));
    }
}

void shouldFailClosedWithoutConnectingWhenMultipleBrokersRespondOnSubnet() {
    FakeBrokerProber prober;
    prober.activeBrokers.insert("192.168.1.4");
    prober.activeBrokers.insert("192.168.1.99");  // Second/rogue MQTT responder on LAN

    FakeBrokerHostStore store;
    FakeEndpointConnector connector;
    connector.reachableAuthenticatedHosts.insert("192.168.1.4");
    connector.reachableAuthenticatedHosts.insert("192.168.1.99");

    MqttDiscoveryCoordinator coordinator("auto", 1883, true, 6, 10000);

    MqttCoordinatorEvent lastEvent = MqttCoordinatorEvent::WaitingForWifi;
    for (int i = 0; i < 60; ++i) {
        lastEvent = coordinator.tick(true, "192.168.1.7", "255.255.255.0", 1000 + i * 50, connector, prober, store);
        if (lastEvent == MqttCoordinatorEvent::ScanFinishedAmbiguous) {
            break;
        }
    }

    TEST_ASSERT_EQUAL((int)MqttCoordinatorEvent::ScanFinishedAmbiguous, (int)lastEvent);
    // CRITICAL SECURITY INVARIANT: never attempt authenticated connect when >1 broker responds.
    TEST_ASSERT_EQUAL_UINT(0, static_cast<unsigned>(connector.attemptedHosts.size()));
    TEST_ASSERT_FALSE(connector.isConnected());
    TEST_ASSERT_TRUE(store.storedHost.empty());
}

void shouldFallbackFromStaleConfiguredIpToSubnetScanAndPersistNewHost() {
    FakeBrokerProber prober;
    prober.activeBrokers.insert("192.168.1.4");

    FakeBrokerHostStore store;
    FakeEndpointConnector connector;
    // Old PC DHCP IP 192.168.1.2 is dead; new PC DHCP IP 192.168.1.4 is alive!
    connector.reachableAuthenticatedHosts.insert("192.168.1.4");

    MqttDiscoveryCoordinator coordinator("192.168.1.2", 1883, true, 8, 10000);

    // Tick 1 tries stale configured host 192.168.1.2 and fails without blocking into a scan yet.
    MqttCoordinatorEvent first = coordinator.tick(true, "192.168.1.7", "255.255.255.0", 1000, connector, prober, store);
    TEST_ASSERT_EQUAL((int)MqttCoordinatorEvent::ConfiguredConnectFailed, (int)first);
    TEST_ASSERT_EQUAL_UINT(1, static_cast<unsigned>(connector.attemptedHosts.size()));
    TEST_ASSERT_EQUAL_STRING("192.168.1.2", connector.attemptedHosts[0].c_str());

    // Subsequent ticks start and step the /24 scan until 192.168.1.4 is discovered and connected.
    MqttCoordinatorEvent finalEvent = MqttCoordinatorEvent::ScanStepInProgress;
    for (int i = 1; i <= 50; ++i) {
        finalEvent = coordinator.tick(true, "192.168.1.7", "255.255.255.0", 1000 + i * 50, connector, prober, store);
        if (finalEvent == MqttCoordinatorEvent::ConnectedDiscovered) {
            break;
        }
    }

    TEST_ASSERT_EQUAL((int)MqttCoordinatorEvent::ConnectedDiscovered, (int)finalEvent);
    TEST_ASSERT_TRUE(connector.isConnected());
    TEST_ASSERT_EQUAL_STRING("192.168.1.4", coordinator.activeHost().c_str());
    TEST_ASSERT_EQUAL_STRING("192.168.1.4", store.storedHost.c_str());
}

void shouldConnectDirectlyViaCachedNvsHostBeforeScanningWhenConfiguredIpIsStale() {
    FakeBrokerProber prober;
    prober.activeBrokers.insert("192.168.1.4");

    FakeBrokerHostStore store;
    store.storedHost = "192.168.1.4";

    FakeEndpointConnector connector;
    connector.reachableAuthenticatedHosts.insert("192.168.1.4");

    MqttDiscoveryCoordinator coordinator("192.168.1.2", 1883, true, 6, 10000);

    TEST_ASSERT_EQUAL(
        (int)MqttCoordinatorEvent::ConfiguredConnectFailed,
        (int)coordinator.tick(true, "192.168.1.7", "255.255.255.0", 1000, connector, prober, store)
    );
    TEST_ASSERT_EQUAL(
        (int)MqttCoordinatorEvent::ConnectedCached,
        (int)coordinator.tick(true, "192.168.1.7", "255.255.255.0", 1050, connector, prober, store)
    );

    TEST_ASSERT_TRUE(connector.isConnected());
    TEST_ASSERT_EQUAL_STRING("192.168.1.4", coordinator.activeHost().c_str());
    TEST_ASSERT_EQUAL(0, prober.batchCalls);  // Zero subnet scan needed!
}

void shouldSupportAutoTokenWithoutTryingLiteralConfiguredHost() {
    FakeBrokerProber prober;
    prober.activeBrokers.insert("192.168.1.4");

    FakeBrokerHostStore store;
    FakeEndpointConnector connector;
    connector.reachableAuthenticatedHosts.insert("192.168.1.4");

    MqttDiscoveryCoordinator coordinator("auto", 1883, true, 16, 10000);

    MqttCoordinatorEvent ev = MqttCoordinatorEvent::WaitingForWifi;
    for (int i = 0; i < 30; ++i) {
        ev = coordinator.tick(true, "192.168.1.7", "255.255.255.0", 1000 + i * 50, connector, prober, store);
        if (ev == MqttCoordinatorEvent::ConnectedDiscovered) {
            break;
        }
    }

    TEST_ASSERT_EQUAL((int)MqttCoordinatorEvent::ConnectedDiscovered, (int)ev);
    TEST_ASSERT_EQUAL_UINT(1, static_cast<unsigned>(connector.attemptedHosts.size()));
    TEST_ASSERT_EQUAL_STRING("192.168.1.4", connector.attemptedHosts[0].c_str());
}

void shouldNotPersistDiscoveredHostWhenAuthenticatedConnectFails() {
    FakeBrokerProber prober;
    prober.activeBrokers.insert("192.168.1.50");

    FakeBrokerHostStore store;
    FakeEndpointConnector connector;  // Rejects credentials on 192.168.1.50

    MqttDiscoveryCoordinator coordinator("auto", 1883, true, 16, 10000);

    MqttCoordinatorEvent ev = MqttCoordinatorEvent::WaitingForWifi;
    for (int i = 0; i < 30; ++i) {
        ev = coordinator.tick(true, "192.168.1.7", "255.255.255.0", 1000 + i * 50, connector, prober, store);
        if (ev == MqttCoordinatorEvent::DiscoveredConnectFailed) {
            break;
        }
    }

    TEST_ASSERT_EQUAL((int)MqttCoordinatorEvent::DiscoveredConnectFailed, (int)ev);
    TEST_ASSERT_TRUE(store.storedHost.empty());
    TEST_ASSERT_EQUAL(0, store.saveCalls);
}

void shouldRespectRetryCooldownAndDisableScanWhenAutoDiscoveryFlagIsFalse() {
    FakeBrokerProber prober;
    prober.activeBrokers.insert("192.168.1.4");

    FakeBrokerHostStore store;
    store.storedHost = "192.168.1.4";

    FakeEndpointConnector connector;
    connector.reachableAuthenticatedHosts.insert("192.168.1.4");

    MqttDiscoveryCoordinator coordinator("192.168.1.2", 1883, false, 6, 10000);

    TEST_ASSERT_EQUAL(
        (int)MqttCoordinatorEvent::ConfiguredConnectFailed,
        (int)coordinator.tick(true, "192.168.1.7", "255.255.255.0", 1000, connector, prober, store)
    );
    TEST_ASSERT_EQUAL(
        (int)MqttCoordinatorEvent::CooldownWaiting,
        (int)coordinator.tick(true, "192.168.1.7", "255.255.255.0", 5000, connector, prober, store)
    );
    TEST_ASSERT_EQUAL(0, prober.batchCalls);
    TEST_ASSERT_EQUAL_UINT(1, static_cast<unsigned>(connector.attemptedHosts.size()));

    // After 10s cooldown expires, retries configured host again
    TEST_ASSERT_EQUAL(
        (int)MqttCoordinatorEvent::ConfiguredConnectFailed,
        (int)coordinator.tick(true, "192.168.1.7", "255.255.255.0", 11001, connector, prober, store)
    );
    TEST_ASSERT_EQUAL_UINT(2, static_cast<unsigned>(connector.attemptedHosts.size()));
}
