#pragma once

#include "display/HouseMood.h"

// Shared snapshot of the node's real, measured state. The main loop owns the
// sensors and connectivity; it fills this struct once per cycle and hands it to
// the indicator LEDs and the display. Neither consumer reads sensors directly,
// which avoids duplicate I2C traffic just to feed the UI.

struct NodeStatus {
    // Connectivity
    bool booting = true;
    bool wifiConnected = false;
    bool mqttConnected = false;

    // Audio
    bool audioServiceReady = false;
    bool audioPlaying = false;

    // Sensor health (real validation sources)
    bool dhtOk = false;
    bool lightSensorOk = false;
    bool co2SensorOk = false;
    bool radarOk = false;

    // Derived fault flags (computed in main loop from real data)
    bool sensorFault = false;
    bool connectivityFaultProlonged = false;
    bool criticalFault = false;

    // Latest valid measurements (mirrors of what is published; never fabricated)
    bool hasTemperature = false;
    float temperatureCelsius = 0.0f;
    bool hasHumidity = false;
    float humidityPercentage = 0.0f;
    bool hasLux = false;
    float luminosityLux = 0.0f;
    bool hasCo2 = false;
    unsigned int co2Ppm = 0;
    bool radarMotionDetected = false;
    bool radarStateKnown = false;
    // True when the radar saw no motion for longer than the configured rest
    // window — real inactivity data driving the resting face.
    bool extendedInactivity = false;

    // House event from Home Assistant (DisplayCommandV1), already expired-checked
    // by the main loop. Empty label = keep the connectivity label.
    HouseMood houseMood = HouseMood::None;
    const char* houseLabel = "";
};
