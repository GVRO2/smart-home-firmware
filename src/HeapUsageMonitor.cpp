#include "HeapUsageMonitor.h"

#include <esp_heap_caps.h>

namespace {
constexpr unsigned long HEAP_LOG_INTERVAL_MS = 5000;
}

HeapUsageMonitor::HeapUsageMonitor()
    : lastLogAt_(0) {}

void HeapUsageMonitor::begin() {
    logSample("boot", false, false, false);
}

void HeapUsageMonitor::loop(unsigned long now, bool wifiConnected, bool mqttConnected, bool audioPlaying) {
    if (now - lastLogAt_ < HEAP_LOG_INTERVAL_MS) {
        return;
    }
    lastLogAt_ = now;
    logSample("sample", wifiConnected, mqttConnected, audioPlaying);
}

void HeapUsageMonitor::logSample(const char* event, bool wifiConnected, bool mqttConnected, bool audioPlaying) {
    // ESP.getMinFreeHeap() is the minimum-ever watermark since boot, so the
    // transient worst case is captured even between log lines.
    Serial.print("[HEAP] event=");
    Serial.print(event);
    Serial.print(" free=");
    Serial.print(ESP.getFreeHeap());
    Serial.print(" min=");
    Serial.print(ESP.getMinFreeHeap());
    Serial.print(" largest=");
    Serial.print(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    Serial.print(" wifi=");
    Serial.print(wifiConnected ? 1 : 0);
    Serial.print(" mqtt=");
    Serial.print(mqttConnected ? 1 : 0);
    Serial.print(" audio=");
    Serial.println(audioPlaying ? 1 : 0);
}
