#pragma once

#include <Arduino.h>

// Heap usage instrumentation for nelson-device-core T1 (resource benchmark).
// Logs free heap, minimum-ever free heap watermark and largest contiguous
// free block so a serial capture under simultaneous load (Wi-Fi + audio +
// OLED + sensors) can establish the baseline required before any ring
// buffer capacity is defined. Purely observational: no control flow depends
// on this class.
class HeapUsageMonitor {
public:
    HeapUsageMonitor();

    void begin();
    void loop(unsigned long now, bool wifiConnected, bool mqttConnected, bool audioPlaying);

private:
    void logSample(const char* event, bool wifiConnected, bool mqttConnected, bool audioPlaying);

    unsigned long lastLogAt_;
};
