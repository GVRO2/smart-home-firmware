#pragma once

#include <string>

// Stable device identity for the diagnostics core (nelson-device-core T5).
// Holds only non-secret identifiers that already appear in MQTT topics;
// never credentials, tokens, serial numbers or network secrets.
class DeviceIdentity {
public:
    DeviceIdentity(const char* deviceId, const char* room)
        : deviceId_(deviceId != nullptr ? deviceId : ""),
          room_(room != nullptr ? room : "") {}

    const std::string& deviceId() const { return deviceId_; }
    const std::string& room() const { return room_; }

private:
    std::string deviceId_;
    std::string room_;
};
