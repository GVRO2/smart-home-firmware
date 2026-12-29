#include "PubSubMqttClientAdapter.h"

#include "AppConfig.h"

PubSubMqttClientAdapter::PubSubMqttClientAdapter(const char* host, int port)
    : host_(host != nullptr ? host : ""),
      port_(port),
      wifiClient_(),
      secureClient_(),
      client_(wifiClient_) {
    client_.setBufferSize(MQTT_PACKET_BUFFER_SIZE);
    client_.setServer(host_.c_str(), static_cast<uint16_t>(port_));
}

void PubSubMqttClientAdapter::enableTls(const char* caCertPem, const char* serverName,
                                        unsigned long handshakeTimeoutSeconds) {
    caCertPem_ = caCertPem;
    serverName_ = serverName;
    tlsEnabled_ = caCertPem_ != nullptr && serverName_ != nullptr;
    if (!tlsEnabled_) {
        return;
    }
    secureClient_.setHandshakeTimeout(handshakeTimeoutSeconds);
    client_.setClient(secureClient_);
}

// Abre a sessao TLS antes do CONNECT do PubSubClient. O PubSubClient 2.8 reusa
// um socket ja conectado, entao usuario e senha so saem depois que o broker
// provou ter um certificado da CA fixada com o nome do servico.
bool PubSubMqttClientAdapter::openTlsSession() {
    if (secureClient_.connected()) {
        return true;
    }
    secureClient_.stop();
    IPAddress address;
    int ok = 0;
    if (address.fromString(host_.c_str())) {
        ok = secureClient_.connect(address, static_cast<uint16_t>(port_), serverName_, caCertPem_, nullptr, nullptr);
    } else {
        // Host por nome: o certificado precisa ter esse nome (verificacao estrita).
        secureClient_.setCACert(caCertPem_);
        ok = secureClient_.connect(host_.c_str(), static_cast<uint16_t>(port_));
    }
    if (ok) {
        lastTlsError_ = 0;
        return true;
    }
    char ignored[2];
    lastTlsError_ = secureClient_.lastError(ignored, sizeof(ignored));
    secureClient_.stop();
    return false;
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
    if (tlsEnabled_ && !openTlsSession()) {
        return false;
    }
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
