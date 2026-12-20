#pragma once

// MQTT credentials are optional: without both a username and a password the
// firmware connects anonymously, which keeps old Secrets.h files working.
// The values come from the gitignored include/Secrets.h and are never logged.
inline bool hasMqttCredentials(const char* username, const char* password) {
    return username != nullptr && password != nullptr && username[0] != '\0' && password[0] != '\0';
}
