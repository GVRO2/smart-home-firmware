#include "LwipMqttBrokerProber.h"

#include <Arduino.h>
#include <errno.h>
#include <fcntl.h>
#include <lwip/sockets.h>

LwipMqttBrokerProber::LwipMqttBrokerProber(unsigned int tcpTimeoutMs, unsigned int handshakeTimeoutMs,
                                           bool verifyMqttHandshake)
    : tcpTimeoutMs_(tcpTimeoutMs == 0 ? 50 : tcpTimeoutMs),
      handshakeTimeoutMs_(handshakeTimeoutMs == 0 ? 150 : handshakeTimeoutMs),
      verifyMqttHandshake_(verifyMqttHandshake) {
}

void LwipMqttBrokerProber::probeBatch(
    uint8_t a,
    uint8_t b,
    uint8_t c,
    const uint8_t* hostOctets,
    size_t count,
    int port,
    std::vector<std::string>& matchedBrokers
) {
    if (hostOctets == nullptr || count == 0 || port <= 0 || port > 65535) {
        return;
    }
    if (count > MqttSubnetScanner::kMaxBatchSize) {
        count = MqttSubnetScanner::kMaxBatchSize;
    }

    int fds[MqttSubnetScanner::kMaxBatchSize];
    bool pending[MqttSubnetScanner::kMaxBatchSize];
    bool tcpConnected[MqttSubnetScanner::kMaxBatchSize];

    for (size_t i = 0; i < count; ++i) {
        fds[i] = -1;
        pending[i] = false;
        tcpConnected[i] = false;

        int fd = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (fd < 0) {
            continue;
        }

        int flags = lwip_fcntl(fd, F_GETFL, 0);
        if (flags < 0 || lwip_fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            lwip_close(fd);
            continue;
        }

        struct sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<uint16_t>(port));
        const uint32_t hostOrderIp =
            (static_cast<uint32_t>(a) << 24) |
            (static_cast<uint32_t>(b) << 16) |
            (static_cast<uint32_t>(c) << 8) |
            static_cast<uint32_t>(hostOctets[i]);
        addr.sin_addr.s_addr = htonl(hostOrderIp);

        const int rc = lwip_connect(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr));
        if (rc == 0) {
            fds[i] = fd;
            tcpConnected[i] = true;
        } else if (errno == EINPROGRESS) {
            fds[i] = fd;
            pending[i] = true;
        } else {
            lwip_close(fd);
        }
    }

    const unsigned long startMs = millis();
    while (true) {
        fd_set writeSet;
        fd_set errSet;
        FD_ZERO(&writeSet);
        FD_ZERO(&errSet);
        int maxFd = -1;
        bool anyPending = false;

        for (size_t i = 0; i < count; ++i) {
            if (pending[i] && fds[i] >= 0) {
                FD_SET(fds[i], &writeSet);
                FD_SET(fds[i], &errSet);
                if (fds[i] > maxFd) {
                    maxFd = fds[i];
                }
                anyPending = true;
            }
        }

        if (!anyPending) {
            break;
        }

        const unsigned long elapsedMs = millis() - startMs;
        if (elapsedMs >= tcpTimeoutMs_) {
            break;
        }

        const unsigned long remainingMs = tcpTimeoutMs_ - elapsedMs;
        struct timeval tv = {};
        tv.tv_sec = static_cast<long>(remainingMs / 1000UL);
        tv.tv_usec = static_cast<long>((remainingMs % 1000UL) * 1000UL);

        const int ready = lwip_select(maxFd + 1, nullptr, &writeSet, &errSet, &tv);
        if (ready <= 0) {
            break;
        }

        for (size_t i = 0; i < count; ++i) {
            if (!pending[i] || fds[i] < 0) {
                continue;
            }
            if (FD_ISSET(fds[i], &writeSet) || FD_ISSET(fds[i], &errSet)) {
                pending[i] = false;
                int soError = -1;
                socklen_t errLen = sizeof(soError);
                if (lwip_getsockopt(fds[i], SOL_SOCKET, SO_ERROR, &soError, &errLen) == 0 && soError == 0) {
                    tcpConnected[i] = true;
                } else {
                    lwip_close(fds[i]);
                    fds[i] = -1;
                }
            }
        }
    }

    for (size_t i = 0; i < count; ++i) {
        if (fds[i] < 0) {
            continue;
        }
        if (tcpConnected[i] && (!verifyMqttHandshake_ || verifyMqttConnackOnConnectedSocket(fds[i]))) {
            matchedBrokers.push_back(formatIpv4Address(a, b, c, hostOctets[i]));
        }
        lwip_close(fds[i]);
        fds[i] = -1;
    }
}

bool LwipMqttBrokerProber::verifyMqttConnackOnConnectedSocket(int fd) const {
    uint8_t packet[40];
    const size_t packetLen = buildAnonymousMqttProbePacket("esp32-probe", packet, sizeof(packet));
    if (packetLen == 0) {
        return false;
    }

    size_t sentTotal = 0;
    const unsigned long startMs = millis();
    while (sentTotal < packetLen) {
        const ssize_t sent = lwip_send(fd, packet + sentTotal, packetLen - sentTotal, 0);
        if (sent > 0) {
            sentTotal += static_cast<size_t>(sent);
            continue;
        }
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if ((millis() - startMs) >= handshakeTimeoutMs_) {
                return false;
            }
            delay(1);
            continue;
        }
        return false;
    }

    uint8_t response[8];
    size_t receivedTotal = 0;
    while (receivedTotal < 4) {
        const unsigned long elapsedMs = millis() - startMs;
        if (elapsedMs >= handshakeTimeoutMs_) {
            return false;
        }
        const unsigned long remainingMs = handshakeTimeoutMs_ - elapsedMs;
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(fd, &readSet);

        struct timeval tv = {};
        tv.tv_sec = static_cast<long>(remainingMs / 1000UL);
        tv.tv_usec = static_cast<long>((remainingMs % 1000UL) * 1000UL);

        const int ready = lwip_select(fd + 1, &readSet, nullptr, nullptr, &tv);
        if (ready <= 0) {
            return false;
        }

        const ssize_t n = lwip_recv(fd, response + receivedTotal, sizeof(response) - receivedTotal, 0);
        if (n <= 0) {
            return false;
        }
        receivedTotal += static_cast<size_t>(n);
    }

    uint8_t returnCode = 0xFF;
    if (!parseMqttProbeConnack(response, receivedTotal, returnCode)) {
        return false;
    }

    if (returnCode == 0x00) {
        const uint8_t disconnectPkt[2] = {0xE0, 0x00};
        lwip_send(fd, disconnectPkt, sizeof(disconnectPkt), 0);
    }
    return true;
}
