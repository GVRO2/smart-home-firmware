#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class MqttDiscoveryStatus {
    Idle,
    Scanning,
    Resolved,
    NotFound,
    AmbiguousMultipleBrokers,
    InvalidLocalSubnet
};

enum class MqttCoordinatorEvent {
    AlreadyConnected,
    WaitingForWifi,
    ConnectedConfigured,
    ConnectedCached,
    ScanStarted,
    ScanStepInProgress,
    ConnectedDiscovered,
    DiscoveredConnectFailed,
    ScanFinishedNotFound,
    ScanFinishedAmbiguous,
    ScanRejectedInvalidSubnet,
    CooldownWaiting,
    ConfiguredConnectFailed
};

bool parseIpv4Address(const char* text, uint8_t out[4]);
std::string formatIpv4Address(uint8_t a, uint8_t b, uint8_t c, uint8_t d);
bool isPrivateLanIpv4(const uint8_t octets[4]);
bool isSupportedLocalScanMask(const uint8_t mask[4]);
bool isSameSubnetIpv4(const char* ipA, const char* ipB, const char* subnetMask);
bool isAutoDiscoveryHostToken(const char* host);

// Builds a minimal MQTT 3.1.1 anonymous CONNECT packet (CleanSession=1, no credentials).
// Returns 0 if clientId is invalid or buffer capacity is insufficient.
size_t buildAnonymousMqttProbePacket(const char* clientId, uint8_t* buffer, size_t capacity);

// Validates a 4-byte MQTT 3.1.1 CONNACK packet (0x20 0x02 <ackFlags> <returnCode 0x00..0x05>).
bool parseMqttProbeConnack(const uint8_t* data, size_t length, uint8_t& outReturnCode);

class IMqttBrokerProber {
public:
    virtual ~IMqttBrokerProber() = default;

    virtual void probeBatch(
        uint8_t a,
        uint8_t b,
        uint8_t c,
        const uint8_t* hostOctets,
        size_t count,
        int port,
        std::vector<std::string>& matchedBrokers
    ) = 0;
};

class IMqttBrokerHostStore {
public:
    virtual ~IMqttBrokerHostStore() = default;

    virtual std::string loadLastBrokerHost() = 0;
    virtual void saveLastBrokerHost(const std::string& host) = 0;
};

class IMqttEndpointConnector {
public:
    virtual ~IMqttEndpointConnector() = default;

    virtual bool isConnected() = 0;
    virtual bool tryConnectEndpoint(const char* host, int port) = 0;
};

class MqttSubnetScanner {
public:
    static constexpr size_t kMaxBatchSize = 16;

    explicit MqttSubnetScanner(uint8_t batchSize = 6);

    bool start(const char* localIp, const char* subnetMask, int port);
    MqttDiscoveryStatus step(IMqttBrokerProber& prober);
    void reset();

    MqttDiscoveryStatus status() const { return status_; }
    const std::string& resolvedHost() const { return resolvedHost_; }
    size_t candidateCount() const { return candidates_.size(); }
    uint8_t firstHostOctet() const { return firstHost_; }
    uint8_t lastHostOctet() const { return lastHost_; }

private:
    void addCandidateUnique(const std::string& ip);

    uint8_t batchSize_;
    MqttDiscoveryStatus status_;
    uint8_t a_;
    uint8_t b_;
    uint8_t c_;
    uint8_t selfHost_;
    uint8_t firstHost_;
    uint8_t lastHost_;
    uint16_t nextHost_;
    int port_;
    std::vector<std::string> candidates_;
    std::string resolvedHost_;
};

class MqttDiscoveryCoordinator {
public:
    MqttDiscoveryCoordinator(
        const char* configuredHost,
        int port,
        bool autoDiscoveryEnabled,
        uint8_t batchSize = 6,
        unsigned long retryCooldownMs = 10000
    );

    MqttCoordinatorEvent tick(
        bool wifiConnected,
        const char* localIp,
        const char* subnetMask,
        unsigned long nowMs,
        IMqttEndpointConnector& connector,
        IMqttBrokerProber& prober,
        IMqttBrokerHostStore& store
    );

    const std::string& activeHost() const { return activeHost_; }
    const std::string& lastDiscoveredHost() const { return scanner_.resolvedHost(); }
    size_t lastCandidateCount() const { return scanner_.candidateCount(); }

private:
    enum class Phase {
        TryConfigured,
        TryCached,
        StartScan,
        Scanning,
        Cooldown
    };

    void enterCooldown(unsigned long nowMs);

    std::string configuredHost_;
    int port_;
    bool autoDiscoveryEnabled_;
    unsigned long retryCooldownMs_;
    MqttSubnetScanner scanner_;
    Phase phase_;
    unsigned long cooldownStartedAtMs_;
    bool hasCooldownTimestamp_;
    std::string activeHost_;
    bool wasConnected_;
};
