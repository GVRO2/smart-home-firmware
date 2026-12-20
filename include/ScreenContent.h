#pragma once

#include <cstdio>

#include <string>

#include "NodeStatus.h"

// Screen content formatting — pure logic, native-testable.
// Lines are sized for a 128x64 OLED with a 6px-wide font (~21 chars/line).

constexpr const char* DISPLAY_VALUE_UNAVAILABLE = "N/D";

// ---------- Environment screen ----------

inline std::string formatTempLine(const NodeStatus& status) {
    if (!status.hasTemperature) return "TEMP: N/D";
    char buf[24];
    snprintf(buf, sizeof(buf), "TEMP: %.1f C", status.temperatureCelsius);
    return buf;
}

inline std::string formatHumLine(const NodeStatus& status) {
    if (!status.hasHumidity) return "UMID: N/D";
    char buf[24];
    snprintf(buf, sizeof(buf), "UMID: %.0f %%", status.humidityPercentage);
    return buf;
}

inline std::string formatCo2Line(const NodeStatus& status) {
    if (!status.hasCo2) return "CO2:  N/D";
    char buf[24];
    snprintf(buf, sizeof(buf), "CO2:  %u ppm", status.co2Ppm);
    return buf;
}

inline std::string formatLuxLine(const NodeStatus& status) {
    if (!status.hasLux) return "LUZ:  N/D";
    char buf[24];
    snprintf(buf, sizeof(buf), "LUZ:  %.0f lx", status.luminosityLux);
    return buf;
}

inline std::string formatRadarLine(const NodeStatus& status) {
    if (!status.radarStateKnown) return "RADAR: N/D";
    return status.radarMotionDetected ? "RADAR: MOVIMENTO" : "RADAR: PARADO";
}

// ---------- Diagnostics screen ----------

// Short status labels fitting 21 columns. Sources are always real:
// Operacional=OK, Desconectado=DESC, Indisponivel=INDISP, Desabilitado=DESAB,
// Nao validado=N/VAL.
enum class DiagState {
    Ok,
    Disconnected,
    Unavailable,
    Disabled,
    NotValidated
};

inline const char* diagStateLabel(DiagState state) {
    switch (state) {
        case DiagState::Ok: return "OK";
        case DiagState::Disconnected: return "DESC";
        case DiagState::Unavailable: return "INDISP";
        case DiagState::Disabled: return "DESAB";
        case DiagState::NotValidated: return "N/VAL";
    }
    return "N/VAL";
}

inline std::string diagLine(const char* name, DiagState state) {
    std::string line(name);
    line += " ";
    line += diagStateLabel(state);
    return line;
}

inline DiagState diagFromConnectivity(bool connected) {
    return connected ? DiagState::Ok : DiagState::Disconnected;
}

inline DiagState diagFromSensor(bool healthy) {
    return healthy ? DiagState::Ok : DiagState::Unavailable;
}

// ---------- Alerts ----------

// Alert rules use only real, measured conditions. Environmental thresholds
// are versioned in AppConfig.h (provisional owner decision, documented there)
// and injected here — never hardcoded in the evaluation logic.

struct AlertList {
    static constexpr int MAX_ALERTS = 4;
    std::string items[MAX_ALERTS];
    int count = 0;

    void add(const char* text) {
        if (count < MAX_ALERTS) {
            items[count++] = text;
        }
    }
};

inline AlertList evaluateAlerts(const NodeStatus& status, unsigned int co2AlertPpm, float tempAlertCelsius) {
    AlertList alerts;
    if (status.booting) {
        return alerts;  // faults during boot are not alerts yet
    }
    if (!status.wifiConnected) {
        alerts.add("WIFI DESCONECTADO");
    } else if (!status.mqttConnected) {
        alerts.add("MQTT DESCONECTADO");
    }
    if (!status.dhtOk) {
        alerts.add("FALHA SENSOR DHT22");
    }
    if (!status.lightSensorOk) {
        alerts.add("FALHA SENSOR BH1750");
    }
    if (!status.co2SensorOk) {
        alerts.add("FALHA SENSOR SCD40");
    }
    if (status.hasCo2 && status.co2Ppm > co2AlertPpm) {
        alerts.add("CO2 ELEVADO");
    }
    if (status.hasTemperature && status.temperatureCelsius > tempAlertCelsius) {
        alerts.add("TEMPERATURA ELEVADA");
    }
    return alerts;
}

inline bool hasActiveAlert(const NodeStatus& status, unsigned int co2AlertPpm, float tempAlertCelsius) {
    return evaluateAlerts(status, co2AlertPpm, tempAlertCelsius).count > 0;
}
