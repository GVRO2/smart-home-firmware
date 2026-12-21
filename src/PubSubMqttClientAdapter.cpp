#include "PubSubMqttClientAdapter.h"

#include "AppConfig.h"

PubSubMqttClientAdapter::PubSubMqttClientAdapter(const char* host, int port)
    : host_(host != nullptr ? host : ""),
      port_(port),
      wifiClient_(),
      client_(wifiClient_) {
    client_.setBufferSize(MQTT_PACKET_BUFFER_SIZE);
    client_.setServer(host_.c_str(), static_cast<uint16_t>(port_));
}

bool PubSubMqttClientAdapter::connected() {
    return client_.connected();
}

void PubSubMqttClientAdapter::setServerEndpoint(const char* host, int port) {
    host_ = (host != nullptr) ? host : "";
    port_ = port;
    client_.setServer(host_.c_str(), static_cast<uint16_t>(port_));
}

bool PubSubMqttClientAdapter::connect(const char* clientId, const char* username, const char* password) {
    if (username != nullptr && password != nullptr) {
        return client_.connect(clientId, username, password);
    }
    return client_.connect(clientId);
}

bool PubSubMqttClientAdapter::publish(const char* topic, const char* payload) {
    return client_.publish(topic, payload);
}

bool PubSubMqttClientAdapter::subscribe(const char* topic) {
    return client_.subscribe(topic);
}

void PubSubMqttClientAdapter::setCallback(MqttMessageCallback callback) {
    client_.setCallback(callback);
}

void PubSubMqttClientAdapter::loop() {
    client_.loop();
}

int PubSubMqttClientAdapter::state() {
    return client_.state();
}
