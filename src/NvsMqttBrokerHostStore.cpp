#include "NvsMqttBrokerHostStore.h"

#include <Arduino.h>
#include <Preferences.h>

namespace {
constexpr const char* kPrefsNamespace = "mqtt-disc";
constexpr const char* kPrefsHostKey = "host";
}

std::string NvsMqttBrokerHostStore::loadLastBrokerHost() {
    Preferences prefs;
    if (!prefs.begin(kPrefsNamespace, true)) {
        return std::string();
    }
    String stored = prefs.getString(kPrefsHostKey, "");
    prefs.end();
    return std::string(stored.c_str());
}

void NvsMqttBrokerHostStore::saveLastBrokerHost(const std::string& host) {
    if (host.empty()) {
        return;
    }
    if (loadLastBrokerHost() == host) {
        return;
    }
    Preferences prefs;
    if (!prefs.begin(kPrefsNamespace, false)) {
        return;
    }
    prefs.putString(kPrefsHostKey, host.c_str());
    prefs.end();
}
