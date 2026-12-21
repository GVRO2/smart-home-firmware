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
    bool connect(const char* clientId, const char* username, const char* password) override;
    bool publish(const char* topic, const char* payload) override;
    bool subscribe(const char* topic) override;
    void setCallback(MqttMessageCallback callback) override;
    void loop() override;
    int state() override;

private:
    std::string host_;
    int port_;
    WiFiClient wifiClient_;
    PubSubClient client_;
};
