#pragma once

#include "MqttTransportPolicy.h"
#include "Secrets.h"

// TLS e o padrao (SEC-11). Desligar so em bancada, nunca no aparelho da casa.
#ifndef MQTT_TLS_ENABLED_VALUE
#define MQTT_TLS_ENABLED_VALUE 1
#endif

#ifndef MQTT_TLS_PORT_VALUE
#define MQTT_TLS_PORT_VALUE 8883
#endif

#if MQTT_TLS_ENABLED_VALUE
// Gerado por smart-home/scripts/dev/mqtt_broker_tls.py firmware-header (fora do Git).
// Sem ele o build falha de proposito: nao existe fallback para texto claro.
#include "MqttTlsCa.h"
#endif

constexpr bool MQTT_TLS_ENABLED = MQTT_TLS_ENABLED_VALUE != 0;
constexpr int MQTT_BROKER_PORT =
    mqtt_transport::brokerPort(MQTT_TLS_ENABLED, MQTT_PORT_VALUE, MQTT_TLS_PORT_VALUE);

#ifndef MQTT_TLS_HANDSHAKE_TIMEOUT_S
#define MQTT_TLS_HANDSHAKE_TIMEOUT_S 8
#endif
