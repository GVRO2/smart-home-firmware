#pragma once

#include <cstdint>

using MqttMessageCallback = void (*)(char* topic, uint8_t* payload, unsigned int length);

class IMqttClient {
public:
    virtual ~IMqttClient() = default;

    virtual bool connected() = 0;
    virtual void setServerEndpoint(const char* host, int port) {
        (void)host;
        (void)port;
    }
    // username and password are nullptr for an anonymous connection.
    virtual bool connect(const char* clientId, const char* username, const char* password) = 0;
    virtual bool publish(const char* topic, const char* payload) = 0;
    virtual bool subscribe(const char* topic) = 0;
    virtual void setCallback(MqttMessageCallback callback) = 0;
    virtual void loop() = 0;
    virtual int state() = 0;
};
