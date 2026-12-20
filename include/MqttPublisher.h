#pragma once

#include <string>

#include "EnvironmentReading.h"
#include "IMqttClient.h"
#include "MqttPublisherPort.h"

class MqttPublisher : public MqttPublisherPort {
public:
    MqttPublisher(
        IMqttClient& client,
        const char* roomSlug,
        const char* deviceExternalId,
        const char* host,
        int port
    );

    void connect() override;
    void ensureConnected() override;
    void loop() override;
    void setAudioCommandTopic(const char* topic);
    // Both values must be non-empty to be used; otherwise the connection is anonymous.
    void setCredentials(const char* username, const char* password);
    void setLocalIpAddress(const std::string& ipAddress);
    bool publishEnvironment(const EnvironmentReading& reading, const std::string& measuredAtUtc) override;

private:
    void connectInternal();
    void subscribeAudioCommands();

    IMqttClient& client_;
    const char* roomSlug_;
    const char* deviceExternalId_;
    const char* host_;
    int port_;
    const char* audioCommandTopic_;
    const char* username_ = nullptr;
    const char* password_ = nullptr;
    std::string localIpAddress_;
    unsigned long lastConnectAttemptAt_;
};
