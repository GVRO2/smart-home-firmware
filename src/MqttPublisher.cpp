#include <Arduino.h>

#include "MqttPublisher.h"

#include <string>

#include "connectivity/ReconnectBackoff.h"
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
    if (client_.connected()) {
        return;
    }

    unsigned long now = millis();
    // Exponential backoff with deterministic per-device jitter (T9, R-03/R-07):
    // 1 s base doubling to a 30 s cap, instead of a fixed retry drumbeat.
    uint32_t retryDelayMs = connectivity::backoffForDeviceMs(deviceExternalId_, consecutiveConnectFailures_);
    if (lastConnectAttemptAt_ != 0 && now - lastConnectAttemptAt_ < retryDelayMs) {
        return;
    }

    connectInternal();
}

void MqttPublisher::loop() {
    if (client_.connected()) {
        client_.loop();
    }
}

void MqttPublisher::setOtaCommandTopic(const char* topic) {
    otaCommandTopic_ = topic;
    subscribeOtaCommands();
}

void MqttPublisher::setDisplayCommandTopic(const char* topic) {
    displayCommandTopic_ = topic;
    subscribeDisplayCommands();
}

void MqttPublisher::setAudioCommandTopic(const char* topic) {
    audioCommandTopic_ = topic;
    subscribeAudioCommands();
}

void MqttPublisher::setCredentials(const char* username, const char* password) {
    username_ = username;
    password_ = password;
}

void MqttPublisher::setLocalIpAddress(const std::string& ipAddress) {
    localIpAddress_ = ipAddress;
    if (localIpAddress_.empty()) {
        Serial.println("[MQTT] MQTT_PAYLOAD_IP_OMITTED reason=invalid_ip");
    } else {
        Serial.print("[MQTT] MQTT_PAYLOAD_IP_INCLUDED ip=");
        Serial.println(localIpAddress_.c_str());
    }
}

bool MqttPublisher::publishEnvironment(const EnvironmentReading& reading, const std::string& measuredAtUtc) {
    if (!client_.connected()) {
        ensureConnected();
    }

    if (!client_.connected()) {
        Serial.print("[MQTT] connected=false state=");
        Serial.println(client_.state());
        Serial.println("[MQTT] publish=skipped reason=mqtt_disconnected");
        return false;
    }

    Serial.print("[MQTT] connected=true host=");
    Serial.print(host_.c_str());
    Serial.print(" port=");
    Serial.println(port_);

    if (!hasValidSensorValue(reading)) {
        Serial.println("[ENV] no_valid_sensor_reading=true");
        Serial.println("[MQTT] publish=skipped reason=no_valid_sensor_reading");
        return false;
    }

    if (measuredAtUtc.empty()) {
        Serial.println("[MQTT] publish=skipped reason=time_unavailable");
        return false;
    }

    std::string topic = buildEnvironmentTopic(roomSlug_, deviceExternalId_);
    std::string payload = buildEnvironmentPayloadJson(reading, roomSlug_, deviceExternalId_, measuredAtUtc.c_str(), localIpAddress_);

    if (payload.empty()) {
        Serial.println("[MQTT] publish=skipped reason=payload_empty");
        return false;
    }

    Serial.print("[MQTT] topic=");
    Serial.println(topic.c_str());
    Serial.print("[MQTT] payload=");
    Serial.println(payload.c_str());

    bool published = client_.publish(topic.c_str(), payload.c_str());
    if (published) {
        Serial.print("[MQTT] publish=success");
        if (!reading.hasTemperature) {
            Serial.print(" warning=temperatureCelsius_omitted");
        }
        if (!reading.hasHumidity) {
            Serial.print(" warning=humidityPercentage_omitted");
        }
        if (!reading.hasLuminosity) {
            Serial.print(" warning=luminosityLux_omitted");
        }
        Serial.println();
    } else {
        Serial.println("[MQTT] publish=failed");
        Serial.print("[MQTT] state=");
        Serial.println(client_.state());
    }

    return published;
}

void MqttPublisher::connectInternal() {
    lastConnectAttemptAt_ = millis();

    if (client_.connected()) {
        return;
    }

    Serial.print("[MQTT] connect_attempt host=");
    Serial.print(host_.c_str());
    Serial.print(" port=");
    Serial.print(port_);
    Serial.print(" clientId=");
    Serial.print(deviceExternalId_);
    bool authenticated = hasMqttCredentials(username_, password_);
    // Only the username is logged, never the password.
    Serial.print(" auth=");
    if (authenticated) {
        Serial.print("password username=");
        Serial.println(username_);
    } else {
        Serial.println("anonymous");
    }
    bool connected = authenticated
        ? client_.connect(deviceExternalId_, username_, password_)
        : client_.connect(deviceExternalId_, nullptr, nullptr);
    if (connected) {
        Serial.println("[MQTT] connected");
        consecutiveConnectFailures_ = 0;
        subscribeAudioCommands();
        subscribeOtaCommands();
        subscribeDisplayCommands();
    } else {
        if (consecutiveConnectFailures_ < 30) {
            ++consecutiveConnectFailures_;
        }
        Serial.print("[MQTT] connect_failed state=");
        Serial.println(client_.state());
        Serial.print("[MQTT] connect_failed host=");
        Serial.print(host_.c_str());
        Serial.print(" port=");
        Serial.println(port_);
    }
}

void MqttPublisher::subscribeAudioCommands() {
    if (audioCommandTopic_ == nullptr || !client_.connected()) {
        return;
    }
    bool subscribed = client_.subscribe(audioCommandTopic_);
    Serial.print("[MQTT] audio_command_subscription topic=");
    Serial.print(audioCommandTopic_);
    Serial.print(" status=");
    Serial.println(subscribed ? "success" : "failed");
}

void MqttPublisher::subscribeDisplayCommands() {
    if (displayCommandTopic_ == nullptr || !client_.connected()) {
        return;
    }
    bool subscribed = client_.subscribe(displayCommandTopic_);
    Serial.print("[MQTT] display_command_subscription topic=");
    Serial.print(displayCommandTopic_);
    Serial.print(" status=");
    Serial.println(subscribed ? "success" : "failed");
}

void MqttPublisher::subscribeOtaCommands() {
    if (otaCommandTopic_ == nullptr || !client_.connected()) {
        return;
    }
    bool subscribed = client_.subscribe(otaCommandTopic_);
    Serial.print("[MQTT] ota_command_subscription topic=");
    Serial.print(otaCommandTopic_);
    Serial.print(" status=");
    Serial.println(subscribed ? "success" : "failed");
}
