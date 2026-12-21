#include "MqttPublisher.h"

#include <string>

#include "MqttCredentials.h"
#include "MqttMessageBuilder.h"

MqttPublisher::MqttPublisher(
    IMqttClient& client,
    const char* roomSlug,
    const char* deviceExternalId,
    const char* host,
    int port
)
    : client_(client),
      roomSlug_(roomSlug),
      deviceExternalId_(deviceExternalId),
      host_(host != nullptr ? host : ""),
      port_(port),
      audioCommandTopic_(nullptr),
      lastConnectAttemptAt_(0) {
}

void MqttPublisher::setBrokerEndpoint(const char* host, int port) {
    host_ = (host != nullptr) ? host : "";
    port_ = port;
    client_.setServerEndpoint(host_.c_str(), port_);
}

bool MqttPublisher::connectToEndpoint(const char* host, int port) {
    setBrokerEndpoint(host, port);
    connectInternal();
    return client_.connected();
}

void MqttPublisher::connect() {
    connectInternal();
}

void MqttPublisher::ensureConnected() {
    if (!client_.connected()) {
        connectInternal();
    }
}

void MqttPublisher::loop() {
    if (client_.connected()) {
        client_.loop();
    }
}

void MqttPublisher::setAudioCommandTopic(const char* topic) {
    audioCommandTopic_ = topic;
    subscribeAudioCommands();
}

bool MqttPublisher::publishEnvironment(const EnvironmentReading& reading, const std::string& measuredAtUtc) {
    if (!client_.connected()) {
        ensureConnected();
    }

    if (!client_.connected()) {
        return false;
    }

    if (!hasValidSensorValue(reading)) {
        return false;
    }

    if (measuredAtUtc.empty()) {
        return false;
    }

    std::string topic = buildEnvironmentTopic(roomSlug_, deviceExternalId_);
    std::string payload = buildEnvironmentPayloadJson(reading, roomSlug_, deviceExternalId_, measuredAtUtc);

    if (payload.empty()) {
        return false;
    }

    return client_.publish(topic.c_str(), payload.c_str());
}

void MqttPublisher::setCredentials(const char* username, const char* password) {
    username_ = username;
    password_ = password;
}

void MqttPublisher::connectInternal() {
    bool connected = hasMqttCredentials(username_, password_)
        ? client_.connect(deviceExternalId_, username_, password_)
        : client_.connect(deviceExternalId_, nullptr, nullptr);
    if (connected) {
        subscribeAudioCommands();
    }
}

void MqttPublisher::subscribeAudioCommands() {
    if (audioCommandTopic_ != nullptr && client_.connected()) {
        client_.subscribe(audioCommandTopic_);
    }
}
