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

void PubSubMqttClientAdapter::setWill(const char* topic, const char* payload, bool retain) {
    willTopic_ = topic != nullptr ? topic : "";
    willPayload_ = payload != nullptr ? payload : "";
    willRetain_ = retain;
    willSet_ = !willTopic_.empty();
}

bool PubSubMqttClientAdapter::connect(const char* clientId, const char* username, const char* password) {
    bool authenticated = username != nullptr && password != nullptr;
    if (willSet_) {
        const char* user = authenticated ? username : nullptr;
        const char* pass = authenticated ? password : nullptr;
        return client_.connect(clientId, user, pass, willTopic_.c_str(), 0, willRetain_, willPayload_.c_str());
    }
    if (authenticated) {
        return client_.connect(clientId, username, password);
    }
    return client_.connect(clientId);
}

bool PubSubMqttClientAdapter::publish(const char* topic, const char* payload) {
    return client_.publish(topic, payload);
}

bool PubSubMqttClientAdapter::publishRetained(const char* topic, const char* payload) {
    return client_.publish(topic, payload, true);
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
