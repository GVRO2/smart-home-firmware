#pragma once

#include <string>

#include "diagnostics/LogLevel.h"

// One serialized diagnostic record ready for delivery. The payload is the
// complete contract v2.0 JSON envelope plus event fields; the topic is the
// MQTT topic chosen by level routing. Sinks that do not publish to MQTT
// (UART, future ring buffer) may ignore the topic.
struct LogRecord {
    std::string topic;
    std::string payload;
    DiagnosticLevel level = DiagnosticLevel::Info;
};

// Fan-out destination for diagnostic records. Implementations must be
// non-blocking and must never log their own failures back through the
// diagnostic pipeline — that recursion rule is structural: a sink receives
// no reference to the logger.
class ILogSink {
public:
    virtual ~ILogSink() = default;

    // Returns true when the record was accepted/delivered by this sink.
    virtual bool write(const LogRecord& record) = 0;
};
