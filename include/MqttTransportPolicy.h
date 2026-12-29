#pragma once

// Transporte MQTT entre o ESP32 e o broker (SEC-11).
//
// Pura e testavel no host: decide porta e forma de sondar o broker. A parte
// Arduino (WiFiClientSecure) fica no PubSubMqttClientAdapter.
//
// Com TLS ligado (padrao):
// - a porta e a do listener TLS (8883), nunca a 1883 do Secrets.h;
// - a descoberta na sub-rede so confirma que a porta TCP esta aberta. Quem
//   prova que e o broker certo e o handshake TLS com a CA fixada e o nome do
//   servico; um impostor na LAN cai ali, antes de receber a senha.
// Sem TLS (so para bancada, MQTT_TLS_ENABLED_VALUE 0): comportamento antigo,
// porta do Secrets.h e sondagem com CONNECT/CONNACK em claro.
namespace mqtt_transport {

constexpr int kDefaultTlsPort = 8883;

constexpr int brokerPort(bool tlsEnabled, int plaintextPort, int tlsPort) {
    return tlsEnabled ? tlsPort : plaintextPort;
}

// true = a sondagem envia CONNECT em claro e espera CONNACK.
constexpr bool probeWithMqttHandshake(bool tlsEnabled) {
    return !tlsEnabled;
}

}  // namespace mqtt_transport
