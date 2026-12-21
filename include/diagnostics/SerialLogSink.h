#pragma once

#include <Arduino.h>

#include "diagnostics/ILogSink.h"

// UART sink for diagnostic records (nelson-device-core T6). Prints the
// serialized v2.0 JSON payload — already redacted upstream — so serial output
// stays parseable and identical in content to what MQTT sinks publish.
// Device-only: not part of the native test build.
class SerialLogSink final : public ILogSink {
public:
    bool write(const LogRecord& record) override {
        Serial.print("[DIAG][");
        Serial.print(diagnosticLevelToString(record.level));
        Serial.print("] ");
        Serial.println(record.payload.c_str());
        return true;
    }
};
