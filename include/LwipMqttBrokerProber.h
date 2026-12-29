#pragma once

#include "MqttBrokerDiscovery.h"

class LwipMqttBrokerProber final : public IMqttBrokerProber {
public:
    // verifyMqttHandshake=false (listener TLS): porta TCP aberta basta para ser
    // candidato; a identidade e provada depois pelo handshake TLS.
    LwipMqttBrokerProber(unsigned int tcpTimeoutMs, unsigned int handshakeTimeoutMs,
                         bool verifyMqttHandshake = true);

    void probeBatch(
        uint8_t a,
        uint8_t b,
        uint8_t c,
        const uint8_t* hostOctets,
        size_t count,
        int port,
        std::vector<std::string>& matchedBrokers
    ) override;

private:
    bool verifyMqttConnackOnConnectedSocket(int fd) const;

    unsigned int tcpTimeoutMs_;
    unsigned int handshakeTimeoutMs_;
    bool verifyMqttHandshake_;
};
