#pragma once

#include <string>

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "IMqttClient.h"

class PubSubMqttClientAdapter final : public IMqttClient {
public:
    PubSubMqttClientAdapter(const char* host, int port);

    bool connected() override;
    void setServerEndpoint(const char* host, int port) override;
    // Configures the Last Will and Testament applied on subsequent connect()
    // calls (nelson-device-core T9). Must be called before connect; the will
    // payload is pre-built offline availability per the v2.0 contract.
    void setWill(const char* topic, const char* payload, bool retain);
    bool connect(const char* clientId, const char* username, const char* password) override;
    bool publish(const char* topic, const char* payload) override;
    bool publishRetained(const char* topic, const char* payload) override;
    bool subscribe(const char* topic) override;
    void setCallback(MqttMessageCallback callback) override;
    void loop() override;
    int state() override;

private:
    std::string host_;
    int port_;
    std::string willTopic_;
    std::string willPayload_;
    bool willRetain_ = false;
    bool willSet_ = false;
    WiFiClient wifiClient_;
    PubSubClient client_;
};
