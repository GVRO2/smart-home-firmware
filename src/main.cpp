#include <Arduino.h>

#include "AppConfig.h"
#include <esp_ota_ops.h>

#include "AudioCommandParser.h"
#include "AudioConfig.h"
#include "AudioPlaybackQueue.h"
#include "AudioPlaybackService.h"
#include "AudioStatusPublisher.h"
#include "ota/OtaUpdateService.h"
#include "ota/Esp32OtaUpdater.h"
#include "ota/MbedTlsOtaSignatureVerifier.h"
#include "ota/OtaTriggerParser.h"
#include "ota/IOtaUpdater.h"
#include "OtaSecurityConfig.h"
#include "Bh1750LightSensor.h"
#include "DhtEnvironmentSensor.h"
#include "GpioPresenceSensor.h"
#include "HeapUsageMonitor.h"
#include "I2sAudioOutputDriver.h"
#include "connectivity/AvailabilityPublisher.h"
#include "connectivity/DeviceHealthResolver.h"
#include "connectivity/HeartbeatPublisher.h"
#include "diagnostics/ConnectivityEventTracker.h"
#include "diagnostics/DiagnosticLogger.h"
#include "diagnostics/DiagnosticRingBuffer.h"
#include "diagnostics/MqttLogSink.h"
#include "diagnostics/SerialLogSink.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"
#include "KnownWifiNetworkProvider.h"
#include "LwipMqttBrokerProber.h"
#include "MqttBrokerDiscovery.h"
#include "MqttMessageBuilder.h"
#include "MqttCredentials.h"
#include "MqttPublisher.h"
#include "NetworkAddressProvider.h"
#include "NvsMqttBrokerHostStore.h"
#include "PubSubMqttClientAdapter.h"
#include "Co2Reading.h"
#include "Scd40Co2Sensor.h"
#include <esp_system.h>

#include "sensors/Scd40ObservationClassifier.h"
#include "system/ResetTelemetry.h"
#include "sensors/SensorHealthMonitor.h"
#include "sensors/SensorHealthReporter.h"
#include "sensors/PresenceReporter.h"
#include "connectivity/LinkReporter.h"
#include "display/DisplayCommandParser.h"
#include "display/HouseMood.h"
#include "sensors/PresenceTracker.h"
#include "Secrets.h"
#include "MqttTransportConfig.h"
// Optional MQTT credentials (ADR-0006). A Secrets.h without them keeps the
// anonymous connection, so older local files still build.
#ifndef MQTT_USERNAME_VALUE
#define MQTT_USERNAME_VALUE ""
#endif
#ifndef MQTT_PASSWORD_VALUE
#define MQTT_PASSWORD_VALUE ""
#endif
#include "DisplayManager.h"
#include "IndicatorState.h"
#include "NodeStatus.h"
#include "NotificationSoundService.h"
#include "ScreenContent.h"
#include "SoundLevelStats.h"
#include "StatusIndicators.h"
#include "TimeProvider.h"
#include "WiFiConnection.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_system.h>
#include <string>

KnownWifiNetworkProvider knownWifiNetworkProvider;
WiFiConnection wifiConnection(knownWifiNetworkProvider);
NetworkAddressProvider networkAddressProvider;
TimeProvider timeProvider;
DhtEnvironmentSensor environmentSensor(DHT_PIN);
Bh1750LightSensor lightSensor(BH1750_I2C_ADDRESS, I2C_SDA_PIN, I2C_SCL_PIN);
GpioPresenceSensor presenceSensor(PRESENCE_SENSOR_PIN);
// RCWL-0516: somente diagnostico serial; nao entra no payload MQTT ate existir contrato no backend.
GpioPresenceSensor radarSensor(RADAR_MOTION_SENSOR_PIN);
// SCD40: CO2 publicado como co2Ppm quando a leitura e valida (smart-home ADR-019).
Scd40Co2Sensor co2Sensor(SCD40_I2C_ADDRESS, Wire);
HeapUsageMonitor heapUsageMonitor;
DeviceIdentity deviceIdentity(DEVICE_EXTERNAL_ID, ROOM_SLUG);
FirmwareIdentity firmwareIdentity;
BootIdentity bootIdentity(esp_random(), esp_random());
PubSubMqttClientAdapter mqttClient(MQTT_HOST_VALUE, MQTT_BROKER_PORT);
MqttPublisher mqttPublisher(mqttClient, ROOM_SLUG, DEVICE_EXTERNAL_ID, MQTT_HOST_VALUE, MQTT_BROKER_PORT);

class MqttPublisherEndpointConnector final : public IMqttEndpointConnector {
public:
    MqttPublisherEndpointConnector(IMqttClient& client, MqttPublisher& publisher)
        : client_(client), publisher_(publisher) {}

    bool isConnected() override {
        return client_.connected();
    }

    bool tryConnectEndpoint(const char* host, int port) override {
        return publisher_.connectToEndpoint(host, port);
    }

private:
    IMqttClient& client_;
    MqttPublisher& publisher_;
};

LwipMqttBrokerProber mqttBrokerProber(MQTT_DISCOVERY_TCP_TIMEOUT_MS, MQTT_DISCOVERY_HANDSHAKE_TIMEOUT_MS,
                                      mqtt_transport::probeWithMqttHandshake(MQTT_TLS_ENABLED));
NvsMqttBrokerHostStore mqttBrokerHostStore;
MqttPublisherEndpointConnector mqttEndpointConnector(mqttClient, mqttPublisher);

static uint32_t uptimeMillis() {
    return static_cast<uint32_t>(millis());
}
DiagnosticRingBuffer diagnosticRing(8192, ROOM_SLUG, DEVICE_EXTERNAL_ID);
connectivity::HeartbeatPublisher heartbeatPublisher(deviceIdentity, firmwareIdentity, bootIdentity, &uptimeMillis);
SensorHealthMonitor::Config co2HealthConfig;
SensorHealthMonitor co2HealthMonitor(co2HealthConfig);
sensors::SensorHealthReporter co2HealthReporter(deviceIdentity, firmwareIdentity, bootIdentity, "scd40");
// Radar como presenca real (spec-lite-radar-presence.md): ocupacao derivada
// do movimento por histerese, publicada em home/{room}/{device}/presence.
sensors::PresenceTracker presenceTracker;
sensors::PresenceReporter presenceReporter(deviceIdentity, firmwareIdentity, bootIdentity);
connectivity::LinkReporter linkReporter(deviceIdentity, firmwareIdentity, bootIdentity);
// DisplayCommandV1: humor da casa no rosto, vindo do Home Assistant.
HouseMoodState houseMoodState;

// Idea #7 reset telemetry: RTC memory survives all resets except genuine power
// loss, so the count grows across reboot loops and restarts on power cycle.
RTC_DATA_ATTR static uint32_t rtcBootCounter = 0;
static int resetReasonRaw = 0;
static uint32_t bootCount = 1;
DiagnosticLogger diagnosticLogger(deviceIdentity, firmwareIdentity, bootIdentity, &uptimeMillis);
SerialLogSink serialLogSink;
MqttLogSink mqttLogSink(mqttClient, &diagnosticRing);
MqttDiscoveryCoordinator mqttDiscoveryCoordinator(
    MQTT_HOST_VALUE,
    MQTT_BROKER_PORT,
    MQTT_BROKER_AUTO_DISCOVERY_ENABLED,
    MQTT_DISCOVERY_BATCH_SIZE,
    MQTT_DISCOVERY_RETRY_COOLDOWN_MS
);
AudioCommandParser audioCommandParser;
I2sAudioOutputDriver audioOutputDriver;
AudioStatusPublisher audioStatusPublisher(mqttClient, ROOM_SLUG, DEVICE_EXTERNAL_ID);
AudioPlaybackQueue audioPlaybackQueue;
AudioPlaybackService audioPlaybackService(audioOutputDriver, audioStatusPublisher, audioPlaybackQueue);
std::string audioCommandTopic = buildAudioCommandTopic(ROOM_SLUG, DEVICE_EXTERNAL_ID);

// OTA (NDC-12/13): updater de hardware + servico orquestrador. O target usa o
// DEVICE_EXTERNAL_ID como identidade do artefato — uma imagem so e aceita se
// foi publicada para ESTE device, nao para outro com hardware igual.
Esp32OtaUpdater esp32OtaUpdater;
#if OTA_SIGNING_ENABLED_VALUE
MbedTlsOtaSignatureVerifier otaSignatureVerifier(OTA_SIGNING_PUBLIC_KEY_PEM);
#endif
OtaUpdateService otaUpdateService([] {
    OtaUpdateService::Config config;
    config.deviceTarget = DEVICE_EXTERNAL_ID;
    config.currentVersion = FIRMWARE_VERSION_VALUE;
    config.maxImageBytes = 0x1F0000;  // slot OTA de partitions_ota.csv
    config.cooldownMs = 60000;
    config.confirmTimeoutMs = 120000;
    config.requireHttps = true;
    config.requireSignature = true;
#if OTA_SIGNING_ENABLED_VALUE
    config.expectedKeyId = OTA_SIGNING_KEY_ID;
#endif
    return config;
}());
std::string otaCommandTopic = "home/" + std::string(ROOM_SLUG) + "/" + DEVICE_EXTERNAL_ID + "/ota/command";
std::string displayCommandTopic = "home/" + std::string(ROOM_SLUG) + "/" + DEVICE_EXTERNAL_ID + "/display/command";
// O core Arduino marca qualquer imagem nova como valida em initArduino(), ANTES do
// setup(), a menos que este hook (simbolo weak em esp32-hal-misc.c) devolva true.
// Sem ele a prova de vida por MQTT abaixo nunca roda e o rollback nunca acontece.
extern "C" bool verifyRollbackLater() { return true; }
// Estado de rollback pendente detectado no boot: so o firmware recem-gravado
// via OTA entra neste modo; boots normais nunca passam por aqui.
bool otaPendingVerify = false;
bool otaBootConfirmDone = false;
unsigned long otaBootStartedAt = 0;
StatusIndicators statusIndicators(RED_LED_PIN, GREEN_LED_PIN);
NotificationSoundService notificationSoundService;
DisplayManager displayManager(OLED_I2C_ADDRESS, OLED_I2C_ADDRESS_ALT, OLED_CONTROLLER_SH1106, OLED_CONTRAST, CO2_ALERT_THRESHOLD_PPM, TEMP_ALERT_THRESHOLD_CELSIUS);
NodeStatus nodeStatus;
bool audioServiceReadyAtBoot = false;
bool bootCompleted = false;
bool firstMqttConnectionSeen = false;
unsigned long lastConnectivityHealthyAt = 0;
unsigned long lastRadarMotionAt = 0;
unsigned long lastRadarSampleAt = 0;
int consecutiveDhtFailures = 0;
int consecutiveLightFailures = 0;
int consecutiveCo2Failures = 0;

unsigned long lastPublishAt = 0;
unsigned long lastHeartbeatAt = 0;

bool heartbeatLedState = false;
bool wifiWasConnected = false;
bool mqttWasConnected = false;
diagnostics::ConnectivityEventTracker connectivityEventTracker;

int statusBlinkRemainingToggles = 0;
bool statusBlinkActive = false;
unsigned long nextStatusBlinkToggleAt = 0;

namespace {
constexpr unsigned long STATUS_BLINK_ON_MS = 80;
constexpr unsigned long STATUS_BLINK_OFF_MS = 120;
constexpr unsigned long STATUS_BLINK_GAP_MS = 240;

bool isStrappingPin(int pin) {
    return pin == 0 || pin == 2 || pin == 4 || pin == 5 || pin == 12 || pin == 15;
}

void printHexAddress(uint8_t address) {
    Serial.print("0x");
    if (address < 16) {
        Serial.print('0');
    }
    Serial.print(address, HEX);
}

void logBootConfig() {
    std::string topic = buildEnvironmentTopic(ROOM_SLUG, DEVICE_EXTERNAL_ID);

    Serial.print("[CONFIG] deviceId=");
    Serial.println(DEVICE_EXTERNAL_ID);
    Serial.print("[CONFIG] room=");
    Serial.println(ROOM_SLUG);
    Serial.print("[CONFIG] mqttHost=");
    Serial.println(MQTT_HOST_VALUE);
    Serial.print("[CONFIG] mqttPort=");
    Serial.println(MQTT_BROKER_PORT);
    Serial.print("[CONFIG] mqttTls=");
    Serial.println(MQTT_TLS_ENABLED ? "on" : "off");
#if OTA_SIGNING_ENABLED_VALUE
    Serial.print("[CONFIG] otaSignedHttps=on keyId=");
    Serial.println(OTA_SIGNING_KEY_ID);
#else
    Serial.println("[CONFIG] otaSignedHttps=off");
#endif
    Serial.print("[CONFIG] mqttAutoDiscovery=");
    Serial.println(MQTT_BROKER_AUTO_DISCOVERY_ENABLED ? "enabled" : "disabled");
    Serial.print("[CONFIG] mqttAuth=");
    Serial.println(hasMqttCredentials(MQTT_USERNAME_VALUE, MQTT_PASSWORD_VALUE) ? "password" : "anonymous");
    Serial.print("[CONFIG] mqttPacketBufferSize=");
    Serial.println(MQTT_PACKET_BUFFER_SIZE);
    Serial.print("[CONFIG] mqttTopic=");
    Serial.println(topic.c_str());
    Serial.print("[CONFIG] dhtPin=");
    Serial.println(DHT_PIN);
    Serial.print("[CONFIG] bh1750Sda=");
    Serial.println(I2C_SDA_PIN);
    Serial.print("[CONFIG] bh1750Scl=");
    Serial.println(I2C_SCL_PIN);
    Serial.print("[CONFIG] bh1750Address=");
    printHexAddress(BH1750_I2C_ADDRESS);
    Serial.println();
    Serial.print("[CONFIG] audioEnabled=");
    Serial.println(AUDIO_PLAYBACK_ENABLED ? "true" : "false");
    Serial.print("[CONFIG] audioCommandTopic=");
    Serial.println(audioCommandTopic.c_str());
    Serial.print("[CONFIG] audioStatusTopic=");
    Serial.println(buildAudioStatusTopic(ROOM_SLUG, DEVICE_EXTERNAL_ID).c_str());
    Serial.print("[CONFIG] audioPins bclk=");
    Serial.print(AUDIO_I2S_BCLK_PIN);
    Serial.print(" lrc=");
    Serial.print(AUDIO_I2S_LRC_PIN);
    Serial.print(" din=");
    Serial.println(AUDIO_I2S_DIN_PIN);
    Serial.print("[CONFIG] presencePin=");
    Serial.print(PRESENCE_SENSOR_PIN);
    Serial.print(PRESENCE_SENSOR_INSTALLED ? " presenceInstalled=true" : " presenceInstalled=false");
    Serial.print(" radarPin=");
    Serial.print(RADAR_MOTION_SENSOR_PIN);
    Serial.print(" soundPin=");
    Serial.print(SOUND_SENSOR_PIN);
    Serial.println(SOUND_SENSOR_INSTALLED ? " soundInstalled=true" : " soundInstalled=false");
}

void logI2cBusScan() {
    int found = 0;
    Serial.print("[I2C] scan sda=");
    Serial.print(I2C_SDA_PIN);
    Serial.print(" scl=");
    Serial.print(I2C_SCL_PIN);
    Serial.print(" devices=");
    for (uint8_t address = 0x08; address < 0x78; ++address) {
        Wire.beginTransmission(address);
        if (Wire.endTransmission() == 0) {
            if (found > 0) {
                Serial.print(",");
            }
            printHexAddress(address);
            found++;
        }
    }
    if (found == 0) {
        Serial.print("none");
    }
    Serial.print(" count=");
    Serial.println(found);
}

void logCo2Measurement(const Scd4xMeasurement& measurement) {
    Serial.print("[SCD40] diagnostic_only=true address=");
    printHexAddress(SCD40_I2C_ADDRESS);
    Serial.print(" restarts=");
    Serial.print(co2Sensor.restartCount());
    if (measurement.isValid) {
        Serial.print(" status=valid co2Ppm=");
        Serial.print(measurement.co2Ppm);
        Serial.print(" temperatureCelsius=");
        Serial.print(measurement.temperatureCelsius, 2);
        Serial.print(" humidityPercentage=");
        Serial.println(measurement.humidityPercentage, 2);
    } else {
        Serial.print(" status=invalid reason=");
        Serial.println(measurement.reason);
    }
}

SoundLevelStats sampleSoundLevel() {
    uint16_t samples[SOUND_SAMPLE_COUNT];
    for (int i = 0; i < SOUND_SAMPLE_COUNT; ++i) {
        samples[i] = static_cast<uint16_t>(analogRead(SOUND_SENSOR_PIN));
        delayMicroseconds(SOUND_SAMPLE_INTERVAL_US);
    }
    return computeSoundLevelStats(samples, SOUND_SAMPLE_COUNT);
}

void logDigitalMotionLine(const char* tag, const char* valueName, const PresenceReading& reading, DigitalLineState state) {
    Serial.print(tag);
    if (reading.isValid) {
        Serial.print(" status=valid line=");
        Serial.print(digitalLineStateToString(state));
        Serial.print(" ");
        Serial.print(valueName);
        Serial.print("=");
        Serial.println(reading.presenceDetected ? "true" : "false");
    } else {
        Serial.print(" status=invalid reason=line_");
        Serial.println(digitalLineStateToString(state));
    }
}

void logWifiStatus() {
    Serial.print("[WIFI] status=");
    if (WiFi.status() == WL_CONNECTED) {
        Serial.print("connected ip=");
        Serial.print(WiFi.localIP());
        Serial.print(" rssi=");
        Serial.print(WiFi.RSSI());
        Serial.println("dBm");
    } else {
        Serial.print("disconnected code=");
        Serial.println(WiFi.status());
    }
}

void logTimeStatus(bool ntpSynced, const String& measuredAt) {
    Serial.print("[TIME] ntpSynced=");
    Serial.print(ntpSynced ? "true" : "false");
    Serial.print(" measuredAt=");
    Serial.println(measuredAt.length() > 0 ? measuredAt : "(unavailable)");
}

void logEnvironmentReading(
    const EnvironmentReading& reading,
    const String& measuredAt,
    const PresenceReading& radarReading,
    const SoundLevelStats& soundStats,
    const Scd4xMeasurement& co2Measurement
) {
    Serial.println("[ENV] Ciclo de leitura iniciado");
    Serial.print("[ENV] deviceId=");
    Serial.print(DEVICE_EXTERNAL_ID);
    Serial.print(" room=");
    Serial.println(ROOM_SLUG);
    logWifiStatus();
    logTimeStatus(timeProvider.isReady(), measuredAt);
    Serial.println();

    Serial.print("[DHT22] status=");
    if (reading.hasTemperature && reading.hasHumidity) {
        Serial.print("valid temperatureCelsius=");
        Serial.print(reading.temperatureCelsius, 2);
        Serial.print(" humidityPercentage=");
        Serial.println(reading.humidityPercentage, 2);
    } else if (reading.hasTemperature || reading.hasHumidity) {
        Serial.print("partial");
        if (reading.hasTemperature) {
            Serial.print(" temperatureCelsius=");
            Serial.print(reading.temperatureCelsius, 2);
        } else {
            Serial.print(" temperatureCelsius=invalid");
        }
        if (reading.hasHumidity) {
            Serial.print(" humidityPercentage=");
            Serial.print(reading.humidityPercentage, 2);
        } else {
            Serial.print(" humidityPercentage=invalid");
        }
        Serial.println(" reason=partial_read");
    } else {
        Serial.println("invalid reason=nan_read");
    }

    Serial.print("[BH1750] status=");
    if (reading.hasLuminosity) {
        Serial.print("valid address=");
        printHexAddress(BH1750_I2C_ADDRESS);
        Serial.print(" luminosityLux=");
        Serial.println(reading.luminosityLux, 2);
    } else {
        Serial.print("invalid reason=");
        Serial.print(lightSensor.isReady() ? "read_failed" : "not_initialized");
        Serial.print(" address=");
        printHexAddress(BH1750_I2C_ADDRESS);
        Serial.println();
    }

    logCo2Measurement(co2Measurement);

    PresenceReading presenceReading;
    presenceReading.isValid = reading.hasPresence;
    presenceReading.presenceDetected = reading.presenceDetected;
    if (PRESENCE_SENSOR_INSTALLED) {
        logDigitalMotionLine("[PRESENCE]", "presenceDetected", presenceReading, presenceSensor.lastLineState());
    } else {
        Serial.println("[PRESENCE] status=disabled reason=sensor_not_installed");
    }
    logDigitalMotionLine("[RADAR] diagnostic_only=true", "motionDetected", radarReading, radarSensor.lastLineState());

    if (!SOUND_SENSOR_INSTALLED) {
        Serial.println("[SOUND] status=disabled reason=sensor_not_installed");
    } else if (soundStats.isValid) {
        Serial.print("[SOUND] diagnostic_only=true connection=unverified");
        Serial.print(" rawMin=");
        Serial.print(soundStats.rawMin);
        Serial.print(" rawMax=");
        Serial.print(soundStats.rawMax);
        Serial.print(" rawAvg=");
        Serial.print(soundStats.rawAverage);
        Serial.print(" peakToPeak=");
        Serial.println(soundStats.peakToPeak);
    } else {
        Serial.println("[SOUND] status=invalid reason=no_samples");
    }

    if (!reading.hasAnyValidValue()) {
        Serial.println("[ENV] no_valid_sensor_reading=true");
    }
    Serial.println();
}

void setHeartbeatLed(bool on) {
    heartbeatLedState = on;
    digitalWrite(HEARTBEAT_LED_PIN, on ? HIGH : LOW);
}

void beginStatusBlink(int blinkCount) {
    if (blinkCount <= 0) {
        return;
    }

    statusBlinkRemainingToggles = blinkCount * 2;
    statusBlinkActive = true;
    nextStatusBlinkToggleAt = millis();
}

void processStatusBlink(unsigned long now) {
    if (!statusBlinkActive || now < nextStatusBlinkToggleAt) {
        return;
    }

    setHeartbeatLed(!heartbeatLedState);
    statusBlinkRemainingToggles--;

    if (statusBlinkRemainingToggles <= 0) {
        statusBlinkActive = false;
        setHeartbeatLed(false);
        nextStatusBlinkToggleAt = now + STATUS_BLINK_GAP_MS;
        return;
    }

    nextStatusBlinkToggleAt = now + (heartbeatLedState ? STATUS_BLINK_ON_MS : STATUS_BLINK_OFF_MS);
}

void processHeartbeat(unsigned long now) {
    if (statusBlinkActive) {
        processStatusBlink(now);
        return;
    }

    if (now - lastHeartbeatAt < HEARTBEAT_INTERVAL_MS) {
        return;
    }

    lastHeartbeatAt = now;
    setHeartbeatLed(!heartbeatLedState);
}


constexpr unsigned long BOOT_COMPLETION_TIMEOUT_MS = 30000;
constexpr int SENSOR_FAULT_CONSECUTIVE_FAILURES = 3;

void updateDerivedFaults(unsigned long now, bool wifiConnected, bool mqttConnected) {
    if (!bootCompleted) {
        nodeStatus.sensorFault = false;
        nodeStatus.connectivityFaultProlonged = false;
        nodeStatus.criticalFault = false;
        return;
    }

    const bool dhtFault = consecutiveDhtFailures >= SENSOR_FAULT_CONSECUTIVE_FAILURES;
    const bool lightFault = consecutiveLightFailures >= SENSOR_FAULT_CONSECUTIVE_FAILURES;
    const bool co2Fault = consecutiveCo2Failures >= SENSOR_FAULT_CONSECUTIVE_FAILURES;
    nodeStatus.dhtOk = !dhtFault;
    nodeStatus.lightSensorOk = !lightFault;
    nodeStatus.co2SensorOk = !co2Fault;
    nodeStatus.sensorFault = dhtFault || lightFault || co2Fault;
    // Critical fault: every environmental sensing path failing at once.
    nodeStatus.criticalFault = dhtFault && lightFault && co2Fault;

    if (wifiConnected && mqttConnected) {
        lastConnectivityHealthyAt = now;
        nodeStatus.connectivityFaultProlonged = false;
    } else {
        nodeStatus.connectivityFaultProlonged =
            lastConnectivityHealthyAt > 0 && (now - lastConnectivityHealthyAt) >= CONNECTIVITY_PROLONGED_FAULT_MS;
    }
}

std::string payloadToString(uint8_t* payload, unsigned int length) {
    std::string value;
    value.reserve(length);
    for (unsigned int i = 0; i < length; ++i) {
        value.push_back(static_cast<char>(payload[i]));
    }
    return value;
}

std::string extractCommandIdBestEffort(const std::string& payload) {
    JsonDocument document;
    if (deserializeJson(document, payload.c_str())) {
        return std::string();
    }
    return std::string(document["commandId"] | document["requestId"] | "");
}

void handleMqttMessage(char* topic, uint8_t* payload, unsigned int length) {
    Serial.print("[MQTT] message_received topic=");
    Serial.print(topic);
    Serial.print(" length=");
    Serial.println(length);

    // OTA: topico proprio, processado antes do gate de audio. Aceite/rejeicao
    // viram evento de diagnostico — observabilidade do NDC-12.
    if (otaCommandTopic == topic) {
        std::string body = payloadToString(payload, length);
        OtaUpdateService::TriggerOutcome outcome = otaUpdateService.onTriggerPayload(body, millis());
        Serial.print("[OTA] trigger=");
        Serial.print(outcome.accepted ? "accepted" : "rejected");
        Serial.print(" reason=");
        Serial.println(outcome.reason);
        DiagnosticEvent otaEvent;
        otaEvent.level = outcome.accepted ? DiagnosticLevel::Info : DiagnosticLevel::Warn;
        otaEvent.code = outcome.accepted ? "ota_trigger_accepted" : "ota_trigger_rejected";
        otaEvent.component = "ota";
        otaEvent.message = outcome.reason;
        diagnosticLogger.record(otaEvent);
        return;
    }

    if (displayCommandTopic == topic) {
        const DisplayCommandParseResult parsed = parseDisplayCommand(payloadToString(payload, length));
        if (!parsed.ok) {
            Serial.print("[DISPLAY] command=rejected reason=");
            Serial.println(parsed.reason);
            return;
        }
        houseMoodState.apply(parsed.command.mood, parsed.command.label.c_str(), parsed.command.durationMs,
                             static_cast<uint32_t>(millis()));
        Serial.print("[DISPLAY] command=applied mood=");
        Serial.print(houseMoodToString(parsed.command.mood));
        Serial.print(" label=");
        Serial.print(parsed.command.label.c_str());
        Serial.print(" durationMs=");
        Serial.println(parsed.command.durationMs);
        return;
    }

    if (audioCommandTopic != topic) {
        return;
    }

    std::string body = payloadToString(payload, length);
    std::string nowUtc = std::string(timeProvider.nowIsoUtc().c_str());
    AudioCommandParseResult parsed = audioCommandParser.parse(body, nowUtc);
    if (!parsed.ok) {
        Serial.print("[AUDIO] command=rejected reason=");
        Serial.println(parsed.reason.c_str());
        audioPlaybackService.reject(extractCommandIdBestEffort(body), parsed.reason.c_str(), parsed.message.c_str(), nowUtc);
        return;
    }

    Serial.print("[AUDIO] command=received commandId=");
    Serial.print(parsed.command.commandId.c_str());
    Serial.print(" type=");
    Serial.println(audioCommandTypeToString(parsed.command.type));
    audioPlaybackService.submit(parsed.command, nowUtc, millis());
}
}

void setup() {
    resetReasonRaw = static_cast<int>(esp_reset_reason());
    bootCount = resettelemetry::nextBootCount(rtcBootCounter, resetReasonRaw);
    rtcBootCounter = bootCount;

    pinMode(HEARTBEAT_LED_PIN, OUTPUT);
    setHeartbeatLed(false);

    Serial.begin(115200);
    delay(1000);

    Serial.println("[BOOT] firmware_start");
    Serial.println("[BOOT] config_loaded");
    heapUsageMonitor.begin();
    diagnosticLogger.addSink(&serialLogSink);
    diagnosticLogger.addSink(&mqttLogSink);
    Serial.print("[BOOT] bootId=");
    Serial.print(bootIdentity.bootId().c_str());
    Serial.print(" firmwareVersion=");
    Serial.print(firmwareIdentity.firmwareVersion().c_str());
    Serial.print(" deviceId=");
    Serial.println(deviceIdentity.deviceId().c_str());
    if (isStrappingPin(DHT_PIN)) {
        Serial.print("[BOOT] warning=dht_pin_is_strapping pin=");
        Serial.println(DHT_PIN);
    }
    logBootConfig();
    beginStatusBlink(1);

    statusIndicators.begin();
    displayManager.configureTiming(DISPLAY_FACE_MS, DISPLAY_ENVIRONMENT_MS, DISPLAY_DIAGNOSTICS_MS, DISPLAY_ALERT_MS, DISPLAY_ANIMATION_FRAME_MS);

    environmentSensor.begin();
    Serial.println("[SENSOR] dht_ready=true");
    displayManager.noteBootStep("dht22 iniciado");
    lightSensor.begin();
    Serial.print("[SENSOR] bh1750_init=");
    Serial.println(lightSensor.isReady() ? "success" : "failed");
    // Wire ja foi iniciado pelo BH1750 nos pinos SDA/SCL compartilhados.
    logI2cBusScan();
    if (OLED_ENABLED) {
        const bool oledReady = displayManager.begin();
        Serial.print("[DISPLAY] oled_init=");
        Serial.print(oledReady ? "success" : "absent_or_failed");
        if (oledReady) {
            Serial.print(" address=");
            printHexAddress(displayManager.resolvedAddress());
            Serial.print(OLED_CONTROLLER_SH1106 ? " controller=sh1106" : " controller=ssd1306_compat");
        }
        Serial.println();
        displayManager.noteBootStep("display oled ativo");
    } else {
        Serial.println("[DISPLAY] oled_init=disabled");
    }
    co2Sensor.begin();
    Serial.print("[SENSOR] scd40_init=");
    Serial.print(co2Sensor.isReady() ? "success" : "failed");
    Serial.print(" reason=");
    Serial.print(co2Sensor.initReason());
    if (co2Sensor.hasSerialNumber()) {
        char serialText[17];
        snprintf(serialText, sizeof(serialText), "%012llX", static_cast<unsigned long long>(co2Sensor.serialNumber()));
        Serial.print(" serial=0x");
        Serial.println(serialText);
    } else {
        Serial.println(" serial=unavailable");
    }
    if (PRESENCE_SENSOR_INSTALLED) {
        presenceSensor.begin();
        Serial.println("[SENSOR] presence_ready=true probe=pull_up_pull_down");
    } else {
        Serial.println("[SENSOR] presence_ready=false reason=sensor_not_installed");
    }
    radarSensor.begin();
    Serial.println("[SENSOR] radar_ready=true probe=pull_up_pull_down diagnostic_only=true");
    if (SOUND_SENSOR_INSTALLED) {
        analogReadResolution(12);
        analogSetPinAttenuation(SOUND_SENSOR_PIN, ADC_11db);
        Serial.println("[SENSOR] sound_ready=true adc=12bit attenuation=11db diagnostic_only=true");
    } else {
        Serial.println("[SENSOR] sound_ready=false reason=sensor_not_installed");
    }
    displayManager.noteBootStep("sensores i2c ativos");
    bool audioReady = audioPlaybackService.begin();
    if (audioReady) {
        notificationSoundService.begin(&audioOutputDriver, NOTIFY_VOLUME);
    }
    audioServiceReadyAtBoot = audioReady;
    displayManager.noteBootStep(audioReady ? "audio pronto" : "audio desabilitado");
    Serial.print("[AUDIO] service_init=");
    Serial.print(audioReady ? "ready" : "disabled");
    Serial.println(" i2s_init=lazy");
#if MQTT_TLS_ENABLED_VALUE
    mqttClient.enableTls(MQTT_TLS_CA_CERT_VALUE, MQTT_TLS_SERVER_NAME_VALUE, MQTT_TLS_HANDSHAKE_TIMEOUT_S);
#endif
    mqttClient.setCallback(handleMqttMessage);
    {
        std::string lwtTopic = "home/" + std::string(ROOM_SLUG) + "/" + DEVICE_EXTERNAL_ID + "/status/availability";
        std::string lwtPayload = connectivity::buildLwtPayload(deviceIdentity, firmwareIdentity, bootIdentity);
        mqttClient.setWill(lwtTopic.c_str(), lwtPayload.c_str(), true);
    }
    mqttPublisher.setCredentials(MQTT_USERNAME_VALUE, MQTT_PASSWORD_VALUE);
    mqttPublisher.setAudioCommandTopic(audioCommandTopic.c_str());
    mqttPublisher.setOtaCommandTopic(otaCommandTopic.c_str());
    mqttPublisher.setDisplayCommandTopic(displayCommandTopic.c_str());
    otaUpdateService.attachUpdater(&esp32OtaUpdater);
#if MQTT_TLS_ENABLED_VALUE
    esp32OtaUpdater.configureTls(MQTT_TLS_CA_CERT_VALUE, MQTT_TLS_SERVER_NAME_VALUE, MQTT_TLS_HANDSHAKE_TIMEOUT_S);
#endif
#if OTA_SIGNING_ENABLED_VALUE
    otaUpdateService.attachSignatureVerifier(&otaSignatureVerifier);
#endif
    // Deteccao de rollback pendente: se esta imagem ainda nao foi confirmada
    // (ESP_OTA_IMG_PENDING_VERIFY), este boot E o teste do firmware novo — o
    // bootloader reverte para a imagem anterior se nao confirmarmos a tempo.
    {
        const esp_partition_t* running = esp_ota_get_running_partition();
        esp_ota_img_states_t otaState = ESP_OTA_IMG_VALID;
        if (running != nullptr && esp_ota_get_state_partition(running, &otaState) == ESP_OK) {
            otaPendingVerify = (otaState == ESP_OTA_IMG_PENDING_VERIFY);
        }
        if (otaPendingVerify) {
            otaBootStartedAt = millis();
            Serial.println("[OTA] boot=pending_verify aguardando prova de vida");
        }
    }
    displayManager.noteBootStep("mqtt configurado");
}

static uint32_t lastRingReplayMs = 0;

void loop() {
    unsigned long now = millis();
    processHeartbeat(now);

    // OTA tick: download nao-bloqueante. true = imagem verificada e assinada;
    // reiniciamos com graciosidade apos publicar o evento — o reboot em si e
    // o mecanismo de ativacao do firmware novo na particao inativa.
    if (otaUpdateService.loop(now)) {
        DiagnosticEvent otaEvent;
        otaEvent.component = "ota";
        otaEvent.level = DiagnosticLevel::Info;
        otaEvent.code = "ota_image_ready_rebooting";
        otaEvent.message = "verified image written to inactive slot, rebooting";
        diagnosticLogger.record(otaEvent);
        Serial.println("[OTA] image_ready — rebooting in 1s");
        delay(1000);
        ESP.restart();
    }

    // Confirmacao de boot do firmware novo (so executa quando este boot veio
    // de uma gravacao OTA): MQTT conectado = prova de vida suficiente, porque
    // um firmware que nao conecta nunca mais receberia updates.
    if (otaPendingVerify && !otaBootConfirmDone) {
        using Decision = OtaUpdateService::BootConfirmDecision;
        Decision decision = OtaUpdateService::decideBootConfirm(
            mqttClient.connected(), now - otaBootStartedAt, otaUpdateService.confirmTimeoutMs());
        if (decision == Decision::MARK_VALID) {
            esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
            otaBootConfirmDone = true;
            Serial.print("[OTA] boot_confirm=mark_valid err=");
            Serial.println(static_cast<int>(err));
            DiagnosticEvent otaEvent;
            otaEvent.component = "ota";
            otaEvent.level = err == ESP_OK ? DiagnosticLevel::Info : DiagnosticLevel::Error;
            otaEvent.code = "ota_boot_confirmed";
            otaEvent.message = "new firmware confirmed healthy, rollback cancelled";
            diagnosticLogger.record(otaEvent);
        } else if (decision == Decision::GIVE_UP) {
            // Nao marcamos valido e reiniciamos: o bootloader ve a imagem sem
            // confirmacao e reverte sozinho para a particao anterior.
            DiagnosticEvent otaEvent;
            otaEvent.component = "ota";
            otaEvent.level = DiagnosticLevel::Error;
            otaEvent.code = "ota_boot_confirm_timeout";
            otaEvent.message = "mqtt never connected in window, rolling back";
            diagnosticLogger.record(otaEvent);
            Serial.println("[OTA] boot_confirm=timeout — reiniciando para rollback");
            delay(1000);
            ESP.restart();
        }
    }

    // Nunca trocar de rede no meio de uma fala ou de um download OTA.
    wifiConnection.ensureConnected(!audioPlaybackService.isPlaying() && otaUpdateService.state() == OtaState::IDLE);
    bool wifiConnected = wifiConnection.isConnected();
    if (wifiConnected && !wifiWasConnected) {
        beginStatusBlink(2);
        String ipAddress = wifiConnection.getLocalIpAddress();
        mqttPublisher.setLocalIpAddress(std::string(ipAddress.c_str()));
    }
    {
        DiagnosticEvent connectivityEvent;
        if (connectivityEventTracker.trackWifi(wifiConnected, connectivityEvent)) {
            diagnosticLogger.record(connectivityEvent);
        }
    }
    wifiWasConnected = wifiConnected;

    timeProvider.ensureSynced();

    if (wifiConnected) {
        String localIp = wifiConnection.getLocalIpAddress();
        String subnetMask = wifiConnection.getSubnetMask();
        MqttCoordinatorEvent discoveryEvent = mqttDiscoveryCoordinator.tick(
            true,
            localIp.c_str(),
            subnetMask.c_str(),
            now,
            mqttEndpointConnector,
            mqttBrokerProber,
            mqttBrokerHostStore
        );
        switch (discoveryEvent) {
            case MqttCoordinatorEvent::ConnectedCached:
                Serial.print("[MQTT_SCAN] status=connected_cached host=");
                Serial.println(mqttDiscoveryCoordinator.activeHost().c_str());
                break;
            case MqttCoordinatorEvent::ScanStarted:
                Serial.print("[MQTT_SCAN] status=started localIp=");
                Serial.print(localIp);
                Serial.print(" mask=");
                Serial.print(subnetMask);
                Serial.print(" port=");
                Serial.println(MQTT_BROKER_PORT);
                break;
            case MqttCoordinatorEvent::ConnectedDiscovered:
                Serial.print("[MQTT_SCAN] status=connected_discovered host=");
                Serial.println(mqttDiscoveryCoordinator.activeHost().c_str());
                break;
            case MqttCoordinatorEvent::DiscoveredConnectFailed:
                Serial.print("[MQTT_SCAN] status=discovered_connect_failed host=");
                Serial.println(mqttDiscoveryCoordinator.lastDiscoveredHost().c_str());
                break;
            case MqttCoordinatorEvent::ScanFinishedNotFound:
                Serial.println("[MQTT_SCAN] status=not_found");
                break;
            case MqttCoordinatorEvent::ScanFinishedAmbiguous:
                Serial.print("[MQTT_SCAN] status=ambiguous_multiple_brokers count=");
                Serial.println(static_cast<unsigned>(mqttDiscoveryCoordinator.lastCandidateCount()));
                break;
            case MqttCoordinatorEvent::ScanRejectedInvalidSubnet:
                Serial.println("[MQTT_SCAN] status=rejected_invalid_subnet");
                break;
            default:
                break;
        }
    } else {
        mqttDiscoveryCoordinator.tick(
            false,
            "",
            "",
            now,
            mqttEndpointConnector,
            mqttBrokerProber,
            mqttBrokerHostStore
        );
    }

    bool mqttConnected = mqttClient.connected();
    if (mqttConnected && !mqttWasConnected) {
        beginStatusBlink(3);
        firstMqttConnectionSeen = true;
        connectivity::publishOnlineAvailability(mqttClient, deviceIdentity, firmwareIdentity, bootIdentity, &uptimeMillis);
    }
    {
        DiagnosticEvent connectivityEvent;
        if (connectivityEventTracker.trackMqtt(mqttConnected, mqttClient.state(), connectivityEvent)) {
            diagnosticLogger.record(connectivityEvent);
        }
    }
    mqttWasConnected = mqttConnected;

    mqttPublisher.loop();
    audioPlaybackService.loop(std::string(timeProvider.nowIsoUtc().c_str()), now);
    heapUsageMonitor.loop(now, wifiConnected, mqttClient.connected(), audioPlaybackService.isPlaying());
    diagnosticLogger.setTimeSynchronized(timeProvider.isReady(), std::string(timeProvider.nowIsoUtc().c_str()));
    diagnosticLogger.loopDrain(2);
    if (mqttConnected && diagnosticRing.size() > 0 && now - lastRingReplayMs >= 200) {
        diagnosticRing.replayBatch(mqttClient, 2);
        lastRingReplayMs = now;
    }
    // Radar amostrado fora do ciclo de 5 s: o RCWL-0516 segura o pino em alto
    // so ~2 s, entao amostrar a cada 5 s perderia movimentos curtos.
    if (now - lastRadarSampleAt >= RADAR_SAMPLE_INTERVAL_MS) {
        lastRadarSampleAt = now;
        const PresenceReading sample = radarSensor.read();
        const bool wasOccupied = presenceTracker.occupied();
        presenceTracker.observe(sample.isValid, sample.presenceDetected, static_cast<uint32_t>(now));
        if (sample.isValid && sample.presenceDetected) {
            lastRadarMotionAt = now;
        }
        if (presenceTracker.occupied() != wasOccupied) {
            Serial.printf("[PRESENCE] occupied=%s motionEvents=%u\n",
                          presenceTracker.occupied() ? "true" : "false",
                          static_cast<unsigned>(presenceTracker.motionEventCount()));
        }
    }
    {
        connectivity::HealthInputs healthInputs;
        healthInputs.wifiConnected = wifiConnected;
        healthInputs.mqttConnected = mqttConnected;
        healthInputs.sensorFault = nodeStatus.sensorFault;
        heartbeatPublisher.setTimeSynchronized(timeProvider.isReady());
        heartbeatPublisher.loop(now, mqttClient, healthInputs);
        co2HealthReporter.loop(now, mqttClient, co2HealthMonitor, co2Sensor.restartCount());
        presenceReporter.loop(static_cast<uint32_t>(now), mqttClient, presenceTracker, timeProvider.isReady());
        connectivity::LinkSnapshot linkSnapshot;
        linkSnapshot.rssiDbm = wifiConnected ? WiFi.RSSI() : 0;
        linkSnapshot.roamer = &wifiConnection.signal();
        linkReporter.loop(static_cast<uint32_t>(now), mqttClient, linkSnapshot, timeProvider.isReady());
    }

    // ---- Node status snapshot for indicators and display ----
    if (!bootCompleted && (firstMqttConnectionSeen || now >= BOOT_COMPLETION_TIMEOUT_MS)) {
        bootCompleted = true;
        Serial.println("[BOOT] boot_completed");
        Serial.printf("[BOOT] reset_reason=%s bootCount=%u\n",
                      resettelemetry::causeName(resetReasonRaw), static_cast<unsigned>(bootCount));
        {
            DiagnosticEvent event;
            event.component = "boot";
            event.level = DiagnosticLevel::Info;
            event.code = "boot_completed";
            event.message = std::string("boot sequence finished ") + resettelemetry::bootEventSuffix(resetReasonRaw, bootCount);
            diagnosticLogger.record(event);
        }
    }
    nodeStatus.booting = !bootCompleted;
    nodeStatus.wifiConnected = wifiConnected;
    nodeStatus.mqttConnected = mqttConnected;
    nodeStatus.audioServiceReady = audioServiceReadyAtBoot;
    nodeStatus.audioPlaying = audioPlaybackService.isPlaying();
    {
        const DigitalLineState radarLine = radarSensor.lastLineState();
        nodeStatus.radarOk = radarLine == DigitalLineState::DrivenHigh || radarLine == DigitalLineState::DrivenLow;
    }
    updateDerivedFaults(now, wifiConnected, mqttConnected);

    statusIndicators.update(inputsFromNodeStatus(nodeStatus), now);
    nodeStatus.houseMood = houseMoodState.current(static_cast<uint32_t>(now));
    nodeStatus.houseLabel = houseMoodState.label();
    displayManager.update(nodeStatus, now);

    // ---- Notification sounds (transitions only; quiet window in UTC) ----
    {
        int minutesOfDayUtc = -1;
        if (timeProvider.isReady()) {
            const String iso = timeProvider.nowIsoUtc();
            // ISO-8601 "YYYY-MM-DDTHH:MM:SSZ" -> HH at [11..12], MM at [14..15]
            if (iso.length() >= 16) {
                minutesOfDayUtc = (iso.substring(11, 13).toInt() * 60) + iso.substring(14, 16).toInt();
            }
        }
        const bool alertEnvActive =
            (nodeStatus.hasCo2 && nodeStatus.co2Ppm > CO2_ALERT_THRESHOLD_PPM) ||
            (nodeStatus.hasTemperature && nodeStatus.temperatureCelsius > TEMP_ALERT_THRESHOLD_CELSIUS);
        const bool externalAudio = audioPlaybackService.isPlaying();
        QuietWindow quietWindow;
        quietWindow.startMinUtc = NOTIFY_QUIET_START_MIN_UTC;
        quietWindow.endMinUtc = NOTIFY_QUIET_END_MIN_UTC;
        notificationSoundService.loop(nodeStatus, alertEnvActive, externalAudio, now, minutesOfDayUtc, quietWindow);
    }

    if (now - lastPublishAt < PUBLISH_INTERVAL_MS) {
        return;
    }

    lastPublishAt = now;

    EnvironmentReading reading = environmentSensor.read();
    lightSensor.readInto(reading);
    if (PRESENCE_SENSOR_INSTALLED) {
        presenceSensor.readInto(reading);
    }
    PresenceReading radarReading = radarSensor.read();
    SoundLevelStats soundStats = SOUND_SENSOR_INSTALLED ? sampleSoundLevel() : computeSoundLevelStats(nullptr, 0);
    Scd4xMeasurement co2Measurement = co2Sensor.read();
    applyCo2Measurement(reading, co2Measurement);

    // T8: feed the common health monitor with the adapter-classified observation.
    // Warmup suppression covers only the initial boot window; post-restart
    // data_not_ready is real evidence and flows through RECOVERING accounting.
    constexpr uint32_t SCD40_WARMUP_END_UPTIME_MS = 12000;
    static uint32_t scd40PostRestartSuppressUntilMs = 0;
    const sensors::ObservationKind scd40Kind =
        sensors::classifyScd40Read(co2Measurement.isValid, co2Measurement.reason,
                                   static_cast<uint32_t>(now), SCD40_WARMUP_END_UPTIME_MS,
                                   scd40PostRestartSuppressUntilMs);
    switch (scd40Kind) {
        case sensors::ObservationKind::Valid:
            co2HealthMonitor.observe(true, nullptr, static_cast<uint32_t>(now));
            break;
        case sensors::ObservationKind::Error:
            co2HealthMonitor.observe(false, co2Measurement.reason, static_cast<uint32_t>(now));
            break;
        case sensors::ObservationKind::RecoveryAttempt:
            co2HealthMonitor.noteRecoveryAttempt(static_cast<uint32_t>(now));
            scd40PostRestartSuppressUntilMs =
                static_cast<uint32_t>(now) + sensors::kScd40PostRestartMeasurementWindowMs;
            break;
        case sensors::ObservationKind::Neutral:
            break;
    }
    {
        static SensorHealthMonitor::State lastReportedCo2State = SensorHealthMonitor::State::Initializing;
        static bool co2StateInitialized = false;
        const SensorHealthMonitor::State currentCo2State = co2HealthMonitor.state();
        if (!co2StateInitialized) {
            co2StateInitialized = true;
            lastReportedCo2State = currentCo2State;
        } else if (currentCo2State != lastReportedCo2State) {
            diagnosticLogger.record(diagnostics::buildSensorTransitionEvent(
                "scd40", co2HealthMonitor.stateNameFor(lastReportedCo2State),
                co2HealthMonitor.stateName()));
            lastReportedCo2State = currentCo2State;
        }
    }
    String measuredAt = timeProvider.nowIsoUtc();

    // Mirror the latest real measurements into the node status (never re-reads sensors).
    nodeStatus.hasTemperature = reading.hasTemperature;
    nodeStatus.temperatureCelsius = reading.temperatureCelsius;
    nodeStatus.hasHumidity = reading.hasHumidity;
    nodeStatus.humidityPercentage = reading.humidityPercentage;
    nodeStatus.hasLux = reading.hasLuminosity;
    nodeStatus.luminosityLux = reading.luminosityLux;
    nodeStatus.hasCo2 = reading.hasCo2;
    nodeStatus.co2Ppm = reading.co2Ppm;
    nodeStatus.radarStateKnown = radarReading.isValid;
    if (radarReading.isValid && radarReading.presenceDetected) {
        lastRadarMotionAt = now;
    }
    nodeStatus.radarMotionDetected = (now - lastRadarMotionAt) < FACE_ATTENTION_WINDOW_MS;
    nodeStatus.extendedInactivity = lastRadarMotionAt > 0 && (now - lastRadarMotionAt) >= FACE_REST_AFTER_MS;

    consecutiveDhtFailures = (reading.hasTemperature || reading.hasHumidity) ? 0 : consecutiveDhtFailures + 1;
    consecutiveLightFailures = reading.hasLuminosity ? 0 : consecutiveLightFailures + 1;
    consecutiveCo2Failures = reading.hasCo2 ? 0 : consecutiveCo2Failures + 1;

    logEnvironmentReading(reading, measuredAt, radarReading, soundStats, co2Measurement);
    bool published = mqttPublisher.publishEnvironment(reading, std::string(measuredAt.c_str()));
    if (published) {
        beginStatusBlink(4);
    }
}
