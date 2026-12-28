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
    void setBrokerEndpoint(const char* host, int port);
    bool connectToEndpoint(const char* host, int port);
    const char* currentHost() const { return host_.c_str(); }
    void setAudioCommandTopic(const char* topic);
    void setOtaCommandTopic(const char* topic);
    void setDisplayCommandTopic(const char* topic);
    // Both values must be non-empty to be used; otherwise the connection is anonymous.
    void setCredentials(const char* username, const char* password);
    void setLocalIpAddress(const std::string& ipAddress);
    bool publishEnvironment(const EnvironmentReading& reading, const std::string& measuredAtUtc) override;

private:
    void connectInternal();
    void subscribeAudioCommands();
    void subscribeOtaCommands();
    void subscribeDisplayCommands();

    IMqttClient& client_;
    const char* roomSlug_;
    const char* deviceExternalId_;
    std::string host_;
    int port_;
    const char* audioCommandTopic_;
    const char* otaCommandTopic_ = nullptr;
    const char* displayCommandTopic_ = nullptr;
    const char* username_ = nullptr;
    const char* password_ = nullptr;
    std::string localIpAddress_;
    unsigned long lastConnectAttemptAt_;
    uint32_t consecutiveConnectFailures_ = 0;
};
