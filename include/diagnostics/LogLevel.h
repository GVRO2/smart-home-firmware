#pragma once

// Severity levels for structured diagnostic events (nelson-device-core T6).
// Exactly the contract v2.0 enum: TRACE does not exist and must never appear.
enum class DiagnosticLevel { Debug, Info, Warn, Error };

inline const char* diagnosticLevelToString(DiagnosticLevel level) {
    switch (level) {
        case DiagnosticLevel::Debug: return "DEBUG";
        case DiagnosticLevel::Info:  return "INFO";
        case DiagnosticLevel::Warn:  return "WARN";
        case DiagnosticLevel::Error: return "ERROR";
    }
    return "INFO";
}
