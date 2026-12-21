#pragma once

#include <string>

// Firmware identity for the diagnostics core (nelson-device-core T5).
// Version is a compile-time constant; commitId is only present when the
// build defines FIRMWARE_COMMIT_ID_VALUE — no secrets, ever.
#ifndef FIRMWARE_VERSION_VALUE
#define FIRMWARE_VERSION_VALUE "0.1.0"
#endif

class FirmwareIdentity {
public:
    FirmwareIdentity() = default;

    std::string firmwareVersion() const { return FIRMWARE_VERSION_VALUE; }

    bool hasCommitId() const {
#ifdef FIRMWARE_COMMIT_ID_VALUE
        return true;
#else
        return false;
#endif
    }

    std::string commitId() const {
#ifdef FIRMWARE_COMMIT_ID_VALUE
        return FIRMWARE_COMMIT_ID_VALUE;
#else
        return "";
#endif
    }
};
