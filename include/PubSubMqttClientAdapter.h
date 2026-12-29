#pragma once

#include <string>

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "IMqttClient.h"

class PubSubMqttClientAdapter final : public IMqttClient {
public:
    PubSubMqttClientAdapter(const char* host, int port);

    // SEC-11: passa a falar TLS. caCertPem e a CA fixada; serverName e o nome
    // exigido no certificado do broker (o IP vem da descoberta, o nome nao).
    // Os ponteiros precisam viver enquanto o adaptador existir.
    void enableTls(const char* caCertPem, const char* serverName, unsigned long handshakeTimeoutSeconds);
    bool tlsEnabled() const { return tlsEnabled_; }
    // Ultimo erro do handshake (codigo mbedTLS, 0 = nenhum). Nunca contem segredo.
    int lastTlsError() const { return lastTlsError_; }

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
    bool openTlsSession();

    WiFiClient wifiClient_;
    WiFiClientSecure secureClient_;
    const char* caCertPem_ = nullptr;
    const char* serverName_ = nullptr;
    bool tlsEnabled_ = false;
    int lastTlsError_ = 0;
    PubSubClient client_;
};
