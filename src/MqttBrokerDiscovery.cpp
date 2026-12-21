#include "MqttBrokerDiscovery.h"

#include <cstdio>
#include <cstring>

namespace {
bool isValidContiguousLastOctetMask(uint8_t maskOctet) {
    // Valid prefixes /24 through /30: 0, 128, 192, 224, 240, 248, 252
    return maskOctet == 0 ||
           maskOctet == 128 ||
           maskOctet == 192 ||
           maskOctet == 224 ||
           maskOctet == 240 ||
           maskOctet == 248 ||
           maskOctet == 252;
}

bool equalsIgnoreCaseAscii(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b - 'A' + 'a') : *b;
        if (ca != cb) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}
}

bool parseIpv4Address(const char* text, uint8_t out[4]) {
    if (text == nullptr || out == nullptr || text[0] == '\0') {
        return false;
    }

    int partIndex = 0;
    int accum = 0;
    int digitsInPart = 0;

    for (const char* p = text; ; ++p) {
        const char ch = *p;
        if (ch >= '0' && ch <= '9') {
            if (digitsInPart > 0 && accum == 0) {
                // Reject leading zeros like "01" to avoid octal ambiguity.
                return false;
            }
            accum = (accum * 10) + (ch - '0');
            ++digitsInPart;
            if (digitsInPart > 3 || accum > 255) {
                return false;
            }
        } else if (ch == '.' || ch == '\0') {
            if (digitsInPart == 0 || partIndex >= 4) {
                return false;
            }
            out[partIndex++] = static_cast<uint8_t>(accum);
            accum = 0;
            digitsInPart = 0;
            if (ch == '\0') {
                break;
            }
        } else {
            return false;
        }
    }

    return partIndex == 4;
}

std::string formatIpv4Address(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    char buffer[16];
    std::snprintf(
        buffer,
        sizeof(buffer),
        "%u.%u.%u.%u",
        static_cast<unsigned>(a),
        static_cast<unsigned>(b),
        static_cast<unsigned>(c),
        static_cast<unsigned>(d)
    );
    return std::string(buffer);
}

bool isPrivateLanIpv4(const uint8_t octets[4]) {
    if (octets == nullptr) {
        return false;
    }
    if (octets[0] == 10) {
        return true;
    }
    if (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31) {
        return true;
    }
    if (octets[0] == 192 && octets[1] == 168) {
        return true;
    }
    return false;
}

bool isSupportedLocalScanMask(const uint8_t mask[4]) {
    if (mask == nullptr) {
        return false;
    }
    return mask[0] == 255 &&
           mask[1] == 255 &&
           mask[2] == 255 &&
           isValidContiguousLastOctetMask(mask[3]);
}

bool isSameSubnetIpv4(const char* ipA, const char* ipB, const char* subnetMask) {
    uint8_t a[4];
    uint8_t b[4];
    uint8_t m[4];
    if (!parseIpv4Address(ipA, a) || !parseIpv4Address(ipB, b) || !parseIpv4Address(subnetMask, m)) {
        return false;
    }
    if (!isSupportedLocalScanMask(m) || !isPrivateLanIpv4(a) || !isPrivateLanIpv4(b)) {
        return false;
    }
    for (int i = 0; i < 4; ++i) {
        if ((a[i] & m[i]) != (b[i] & m[i])) {
            return false;
        }
    }
    const uint8_t networkHost = static_cast<uint8_t>(a[3] & m[3]);
    const uint8_t broadcastHost = static_cast<uint8_t>(a[3] | (~m[3] & 0xFF));
    return b[3] > networkHost && b[3] < broadcastHost;
}

bool isAutoDiscoveryHostToken(const char* host) {
    if (host == nullptr || host[0] == '\0') {
        return true;
    }
    return equalsIgnoreCaseAscii(host, "auto") || equalsIgnoreCaseAscii(host, "auto-lan");
}

size_t buildAnonymousMqttProbePacket(const char* clientId, uint8_t* buffer, size_t capacity) {
    if (clientId == nullptr || buffer == nullptr) {
        return 0;
    }
    const size_t clientIdLen = std::strlen(clientId);
    if (clientIdLen == 0 || clientIdLen > 64) {
        return 0;
    }

    // Variable header (10 bytes: 00 04 'M' 'Q' 'T' 'T' 04 02 00 05) + payload (2 + clientIdLen)
    const size_t remainingLength = 10 + 2 + clientIdLen;
    if (remainingLength > 127) {
        return 0;
    }
    const size_t totalLength = 2 + remainingLength;
    if (capacity < totalLength) {
        return 0;
    }

    size_t idx = 0;
    buffer[idx++] = 0x10; // MQTT CONNECT
    buffer[idx++] = static_cast<uint8_t>(remainingLength);
    buffer[idx++] = 0x00;
    buffer[idx++] = 0x04;
    buffer[idx++] = 'M';
    buffer[idx++] = 'Q';
    buffer[idx++] = 'T';
    buffer[idx++] = 'T';
    buffer[idx++] = 0x04; // Protocol Level 4 (MQTT 3.1.1)
    buffer[idx++] = 0x02; // Connect Flags: Clean Session ONLY (no username, no password)
    buffer[idx++] = 0x00; // Keep Alive MSB
    buffer[idx++] = 0x05; // Keep Alive LSB (5s)
    buffer[idx++] = static_cast<uint8_t>((clientIdLen >> 8) & 0xFF);
    buffer[idx++] = static_cast<uint8_t>(clientIdLen & 0xFF);
    std::memcpy(buffer + idx, clientId, clientIdLen);
    idx += clientIdLen;
    return idx;
}

bool parseMqttProbeConnack(const uint8_t* data, size_t length, uint8_t& outReturnCode) {
    if (data == nullptr || length < 4) {
        return false;
    }
    // Fixed header: 0x20 (CONNACK), remaining length: 0x02
    if (data[0] != 0x20 || data[1] != 0x02) {
        return false;
    }
    // Connect Acknowledge Flags: bits 7..1 are reserved and MUST be 0 in MQTT 3.1.1
    if ((data[2] & 0xFE) != 0x00) {
        return false;
    }
    // MQTT 3.1.1 return codes are 0x00..0x05 (0x00 accepted, 0x04/0x05 auth required/not authorized)
    if (data[3] > 0x05) {
        return false;
    }
    outReturnCode = data[3];
    return true;
}

MqttSubnetScanner::MqttSubnetScanner(uint8_t batchSize)
    : batchSize_(batchSize == 0 ? 1 : (batchSize > kMaxBatchSize ? static_cast<uint8_t>(kMaxBatchSize) : batchSize)),
      status_(MqttDiscoveryStatus::Idle),
      a_(0),
      b_(0),
      c_(0),
      selfHost_(0),
      firstHost_(1),
      lastHost_(254),
      nextHost_(1),
      port_(1883) {
}

void MqttSubnetScanner::reset() {
    status_ = MqttDiscoveryStatus::Idle;
    candidates_.clear();
    resolvedHost_.clear();
    nextHost_ = 1;
}

bool MqttSubnetScanner::start(const char* localIp, const char* subnetMask, int port) {
    reset();

    uint8_t ipOctets[4];
    uint8_t maskOctets[4];
    if (port <= 0 || port > 65535 ||
        !parseIpv4Address(localIp, ipOctets) ||
        !parseIpv4Address(subnetMask, maskOctets) ||
        !isPrivateLanIpv4(ipOctets) ||
        !isSupportedLocalScanMask(maskOctets)) {
        status_ = MqttDiscoveryStatus::InvalidLocalSubnet;
        return false;
    }

    const uint8_t networkHost = static_cast<uint8_t>(ipOctets[3] & maskOctets[3]);
    const uint8_t broadcastHost = static_cast<uint8_t>(ipOctets[3] | (~maskOctets[3] & 0xFF));
    if (broadcastHost <= networkHost + 1) {
        status_ = MqttDiscoveryStatus::InvalidLocalSubnet;
        return false;
    }

    a_ = ipOctets[0];
    b_ = ipOctets[1];
    c_ = ipOctets[2];
    selfHost_ = ipOctets[3];
    firstHost_ = static_cast<uint8_t>(networkHost + 1);
    lastHost_ = static_cast<uint8_t>(broadcastHost - 1);
    nextHost_ = firstHost_;
    port_ = port;
    status_ = MqttDiscoveryStatus::Scanning;
    return true;
}

void MqttSubnetScanner::addCandidateUnique(const std::string& ip) {
    for (const std::string& existing : candidates_) {
        if (existing == ip) {
            return;
        }
    }
    candidates_.push_back(ip);
}

MqttDiscoveryStatus MqttSubnetScanner::step(IMqttBrokerProber& prober) {
    if (status_ != MqttDiscoveryStatus::Scanning) {
        return status_;
    }

    uint8_t batch[kMaxBatchSize];
    size_t count = 0;

    while (count < batchSize_ && nextHost_ <= lastHost_) {
        const uint8_t candidateOctet = static_cast<uint8_t>(nextHost_);
        ++nextHost_;
        if (candidateOctet == selfHost_) {
            continue;
        }
        batch[count++] = candidateOctet;
    }

    if (count > 0) {
        std::vector<std::string> batchMatches;
        prober.probeBatch(a_, b_, c_, batch, count, port_, batchMatches);
        for (const std::string& match : batchMatches) {
            addCandidateUnique(match);
        }
    }

    if (candidates_.size() > 1) {
        status_ = MqttDiscoveryStatus::AmbiguousMultipleBrokers;
        return status_;
    }

    if (nextHost_ > lastHost_) {
        if (candidates_.empty()) {
            status_ = MqttDiscoveryStatus::NotFound;
        } else if (candidates_.size() == 1) {
            resolvedHost_ = candidates_[0];
            status_ = MqttDiscoveryStatus::Resolved;
        } else {
            status_ = MqttDiscoveryStatus::AmbiguousMultipleBrokers;
        }
    }

    return status_;
}

MqttDiscoveryCoordinator::MqttDiscoveryCoordinator(
    const char* configuredHost,
    int port,
    bool autoDiscoveryEnabled,
    uint8_t batchSize,
    unsigned long retryCooldownMs
)
    : configuredHost_(configuredHost != nullptr ? configuredHost : ""),
      port_(port),
      autoDiscoveryEnabled_(autoDiscoveryEnabled),
      retryCooldownMs_(retryCooldownMs),
      scanner_(batchSize),
      phase_(isAutoDiscoveryHostToken(configuredHost) ? Phase::TryCached : Phase::TryConfigured),
      cooldownStartedAtMs_(0),
      hasCooldownTimestamp_(false),
      activeHost_(configuredHost != nullptr ? configuredHost : ""),
      wasConnected_(false) {
}

void MqttDiscoveryCoordinator::enterCooldown(unsigned long nowMs) {
    phase_ = Phase::Cooldown;
    cooldownStartedAtMs_ = nowMs;
    hasCooldownTimestamp_ = true;
}

MqttCoordinatorEvent MqttDiscoveryCoordinator::tick(
    bool wifiConnected,
    const char* localIp,
    const char* subnetMask,
    unsigned long nowMs,
    IMqttEndpointConnector& connector,
    IMqttBrokerProber& prober,
    IMqttBrokerHostStore& store
) {
    if (connector.isConnected()) {
        wasConnected_ = true;
        return MqttCoordinatorEvent::AlreadyConnected;
    }

    if (wasConnected_) {
        // Connection dropped after previously succeeding: retry the last active host or start cycle fresh.
        wasConnected_ = false;
        scanner_.reset();
        hasCooldownTimestamp_ = false;
        phase_ = isAutoDiscoveryHostToken(configuredHost_.c_str()) ? Phase::TryCached : Phase::TryConfigured;
    }

    if (!wifiConnected) {
        scanner_.reset();
        hasCooldownTimestamp_ = false;
        phase_ = isAutoDiscoveryHostToken(configuredHost_.c_str()) ? Phase::TryCached : Phase::TryConfigured;
        return MqttCoordinatorEvent::WaitingForWifi;
    }

    if (phase_ == Phase::Cooldown) {
        if (hasCooldownTimestamp_ && (nowMs - cooldownStartedAtMs_) < retryCooldownMs_) {
            return MqttCoordinatorEvent::CooldownWaiting;
        }
        hasCooldownTimestamp_ = false;
        phase_ = isAutoDiscoveryHostToken(configuredHost_.c_str()) ? Phase::TryCached : Phase::TryConfigured;
    }

    if (phase_ == Phase::TryConfigured) {
        if (isAutoDiscoveryHostToken(configuredHost_.c_str())) {
            phase_ = autoDiscoveryEnabled_ ? Phase::TryCached : Phase::Cooldown;
            if (!autoDiscoveryEnabled_) {
                enterCooldown(nowMs);
                return MqttCoordinatorEvent::ConfiguredConnectFailed;
            }
        } else {
            if (connector.tryConnectEndpoint(configuredHost_.c_str(), port_)) {
                activeHost_ = configuredHost_;
                wasConnected_ = true;
                uint8_t ipCheck[4];
                if (parseIpv4Address(configuredHost_.c_str(), ipCheck) && isPrivateLanIpv4(ipCheck)) {
                    store.saveLastBrokerHost(configuredHost_);
                }
                return MqttCoordinatorEvent::ConnectedConfigured;
            }
            if (!autoDiscoveryEnabled_) {
                enterCooldown(nowMs);
                return MqttCoordinatorEvent::ConfiguredConnectFailed;
            }
            phase_ = Phase::TryCached;
            return MqttCoordinatorEvent::ConfiguredConnectFailed;
        }
    }

    if (phase_ == Phase::TryCached) {
        if (!autoDiscoveryEnabled_) {
            enterCooldown(nowMs);
            return MqttCoordinatorEvent::ConfiguredConnectFailed;
        }
        const std::string cached = store.loadLastBrokerHost();
        const bool sameAsTriedConfigured =
            !isAutoDiscoveryHostToken(configuredHost_.c_str()) && (cached == configuredHost_);
        if (!cached.empty() &&
            !sameAsTriedConfigured &&
            isSameSubnetIpv4(localIp, cached.c_str(), subnetMask) &&
            !equalsIgnoreCaseAscii(cached.c_str(), localIp)) {
            if (connector.tryConnectEndpoint(cached.c_str(), port_)) {
                activeHost_ = cached;
                wasConnected_ = true;
                return MqttCoordinatorEvent::ConnectedCached;
            }
        }
        phase_ = Phase::StartScan;
    }

    if (phase_ == Phase::StartScan) {
        if (!scanner_.start(localIp, subnetMask, port_)) {
            enterCooldown(nowMs);
            return MqttCoordinatorEvent::ScanRejectedInvalidSubnet;
        }
        phase_ = Phase::Scanning;
        return MqttCoordinatorEvent::ScanStarted;
    }

    if (phase_ == Phase::Scanning) {
        const MqttDiscoveryStatus status = scanner_.step(prober);
        if (status == MqttDiscoveryStatus::Scanning) {
            return MqttCoordinatorEvent::ScanStepInProgress;
        }
        if (status == MqttDiscoveryStatus::NotFound) {
            enterCooldown(nowMs);
            return MqttCoordinatorEvent::ScanFinishedNotFound;
        }
        if (status == MqttDiscoveryStatus::AmbiguousMultipleBrokers) {
            enterCooldown(nowMs);
            return MqttCoordinatorEvent::ScanFinishedAmbiguous;
        }
        if (status == MqttDiscoveryStatus::Resolved) {
            const std::string discovered = scanner_.resolvedHost();
            if (connector.tryConnectEndpoint(discovered.c_str(), port_)) {
                activeHost_ = discovered;
                wasConnected_ = true;
                store.saveLastBrokerHost(discovered);
                return MqttCoordinatorEvent::ConnectedDiscovered;
            }
            enterCooldown(nowMs);
            return MqttCoordinatorEvent::DiscoveredConnectFailed;
        }
        enterCooldown(nowMs);
        return MqttCoordinatorEvent::ScanRejectedInvalidSubnet;
    }

    return MqttCoordinatorEvent::CooldownWaiting;
}
