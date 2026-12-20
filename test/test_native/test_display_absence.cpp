#include <unity.h>

#include "DisplayManager.h"
#include "StatusIndicators.h"

#include "../../src/DisplayManager.cpp"
#include "../../src/StatusIndicators.cpp"

// Ausencia do OLED: sem hardware I2C o begin falha, update vira no-op e nada
// no fluxo ambiental e afetado (o display nunca pode derrubar a coleta).
void shouldStayInertWhenOledAbsent() {
    DisplayManager display(0x3C, 0x3D, false, 120);
    TEST_ASSERT_FALSE(display.begin());
    TEST_ASSERT_FALSE(display.isReady());

    NodeStatus status;
    status.booting = false;
    status.wifiConnected = true;
    status.mqttConnected = true;
    // Must not crash or change readiness even when hammered with updates.
    for (unsigned long t = 0; t < 60000; t += 120) {
        display.update(status, t);
    }
    TEST_ASSERT_FALSE(display.isReady());
}

void shouldReportZeroAddressWhenOledAbsent() {
    DisplayManager display(0x3C, 0x3D, false, 120);
    display.begin();
    TEST_ASSERT_EQUAL_UINT8(0, display.resolvedAddress());
}

// LEDs sem hardware: o begin nativo falha e update nao quebra o ciclo.
void shouldStayInertWhenLedPinsUnavailable() {
    StatusIndicators leds(18, 19);
    TEST_ASSERT_FALSE(leds.begin());
    IndicatorInputs inputs;
    inputs.wifiConnected = true;
    inputs.mqttConnected = true;
    for (unsigned long t = 0; t < 5000; t += 50) {
        leds.update(inputs, t);
    }
}
