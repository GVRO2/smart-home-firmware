#pragma once

#include <cstdint>
#include <string>

#include "diagnostics/LogLevel.h"

// Structured diagnostic event (contract v2.0 DiagnosticEventV1 fields).
// Produced by firmware subsystems, redacted and fanned out by DiagnosticLogger.
// repeatCount counts merged identical occurrences (same component+code+level)
// suppressed while the first instance was still queued.
struct DiagnosticEvent {
    std::string component;
    DiagnosticLevel level = DiagnosticLevel::Info;
    std::string code;
    std::string message;
    uint32_t repeatCount = 1;
};
