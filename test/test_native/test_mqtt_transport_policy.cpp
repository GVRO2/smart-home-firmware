#include <unity.h>

#include "MqttTransportPolicy.h"

// SEC-11: com TLS a placa fala com a 8883 e a descoberta nao manda CONNECT em
// claro (o CONNACK so existe na 1883). Sem TLS, o comportamento antigo.

void shouldUseTheTlsPortWhenTlsIsEnabled() {
    TEST_ASSERT_EQUAL_INT(8883, mqtt_transport::brokerPort(true, 1883, 8883));
    TEST_ASSERT_EQUAL_INT(8884, mqtt_transport::brokerPort(true, 1883, 8884));
}

void shouldKeepThePlaintextPortOnlyWhenTlsIsDisabled() {
    TEST_ASSERT_EQUAL_INT(1883, mqtt_transport::brokerPort(false, 1883, 8883));
}

void shouldNotSendAPlaintextMqttProbeToTheTlsListener() {
    TEST_ASSERT_FALSE(mqtt_transport::probeWithMqttHandshake(true));
    TEST_ASSERT_TRUE(mqtt_transport::probeWithMqttHandshake(false));
}

void shouldDefaultToTheStandardMqttTlsPort() {
    TEST_ASSERT_EQUAL_INT(8883, mqtt_transport::kDefaultTlsPort);
}
