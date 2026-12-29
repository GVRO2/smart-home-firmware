#include <unity.h>

#include <ArduinoJson.h>

#include <string>

#include "AudioCommandParser.h"
#include "AudioConfig.h"
#include "AudioPlaybackQueue.h"
#include "AudioStatusPublisher.h"
#include "EnvironmentReading.h"
#include "IMqttClient.h"
#include "MqttCredentials.h"
#include "mocks/MockAudioOutputDriver.h"
#include "MqttMessageBuilder.h"
#include "MqttPublisher.h"
#include "TimeFormatting.h"
#include "WavPcmAudio.h"

#include "../../src/AudioCommandParser.cpp"
#include "../../src/AudioPlaybackQueue.cpp"
#include "../../src/AudioPlaybackService.cpp"
#include "../../src/AudioStatusPublisher.cpp"

namespace {
class FakeMqttClient final : public IMqttClient {
public:
    bool connectedValue = false;
    bool connectResult = true;
    bool publishResult = true;
    int stateValue = -1;
    int connectCalls = 0;
    int publishCalls = 0;
    int subscribeCalls = 0;
    int loopCalls = 0;
    std::string lastClientId;
    bool lastConnectHadCredentials = false;
    std::string lastUsername;
    std::string lastPassword;
    std::string lastTopic;
    std::string lastPayload;
    std::string lastSubscription;

    bool connected() override {
        return connectedValue;
    }

    bool connect(const char* clientId, const char* username, const char* password) override {
        ++connectCalls;
        lastClientId = clientId;
        lastConnectHadCredentials = username != nullptr && password != nullptr;
        lastUsername = username != nullptr ? username : "";
        lastPassword = password != nullptr ? password : "";
        connectedValue = connectResult;
        return connectResult;
    }

    bool publish(const char* topic, const char* payload) override {
        ++publishCalls;
        lastTopic = topic;
        lastPayload = payload;
        return publishResult;
    }

    bool subscribe(const char* topic) override {
        ++subscribeCalls;
        lastSubscription = topic;
        return true;
    }

    void setCallback(MqttMessageCallback) override {
    }

    void loop() override {
        ++loopCalls;
    }

    int state() override {
        return stateValue;
    }
};

void assertAudioStatusPayload(
    const std::string& payload,
    const char* expectedState,
    const char* expectedCommandId,
    const char* expectedMessage,
    const char* expectedReportedAt,
    const char* expectedReason = nullptr
) {
    JsonDocument document;
    DeserializationError error = deserializeJson(document, payload.c_str());
    TEST_ASSERT_EQUAL(DeserializationError::Ok, error.code());
    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", document["deviceId"]);
    TEST_ASSERT_EQUAL_STRING("bedroom", document["room"]);
    TEST_ASSERT_EQUAL_STRING(expectedCommandId, document["commandId"]);
    TEST_ASSERT_EQUAL_STRING(expectedState, document["state"]);
    TEST_ASSERT_EQUAL_STRING(expectedMessage, document["message"]);
    TEST_ASSERT_EQUAL_STRING(expectedReportedAt, document["reportedAt"]);
    if (expectedReason == nullptr) {
        TEST_ASSERT_TRUE(document["reason"].isNull());
    } else {
        TEST_ASSERT_EQUAL_STRING(expectedReason, document["reason"]);
    }
}

void setUp() {}
void tearDown() {}
}

void shouldAcceptReadingWhenTemperatureAndHumidityAreValid();
void shouldAcceptReadingWhenOnlyTemperatureIsValid();
void shouldAcceptReadingWhenOnlyHumidityIsValid();
void shouldRejectReadingWhenAllSensorValuesAreInvalid();
void shouldRejectReadingWhenTemperatureIsBelowMinimum();
void shouldRejectReadingWhenTemperatureIsAboveMaximum();
void shouldRejectReadingWhenHumidityIsBelowMinimum();
void shouldRejectReadingWhenHumidityIsAboveMaximum();
void shouldAcceptReadingWhenLuminosityIsValid();
void shouldRejectReadingWhenLuminosityIsInvalid();
void shouldAcceptReadingWhenPresenceIsValid();
void shouldAcceptReadingWhenPresenceIsFalse();
void shouldBeCollisionFreeAndSafe();
void shouldClassifyLineAsFloatingWhenLevelFollowsInternalPull();
void shouldClassifyLineAsDrivenLowWhenSensorHoldsLowAgainstPullUp();
void shouldClassifyLineAsDrivenHighWhenSensorHoldsHighAgainstPullDown();
void shouldClassifyLineAsInconsistentWhenLevelOpposesBothPulls();
void shouldNotReportPresenceFromFloatingLine();
void shouldNotReportPresenceFromInconsistentLine();
void shouldReportNoPresenceFromDrivenLowLine();
void shouldReportPresenceFromDrivenHighLine();
void shouldNameDigitalLineStatesForSerialLogs();
void shouldComputeSoundStatsFromSamples();
void shouldRejectSoundStatsWithoutSamples();
void shouldNotOverflowSoundAverageAtFullScale();
void shouldMatchDocumentedHardwareMap();
void shouldNotDeclarePresenceSensorWithoutInstalledHardware();
void shouldNotSampleSoundSensorWithoutInstalledHardware();
void shouldOnlyProbeDigitalMotionLinesOnPinsWithInternalPulls();
void shouldComputeSensirionCrcReferenceVector();
void shouldDecodeValidScd4xMeasurement();
void shouldRejectScd4xMeasurementWithBadCrc();
void shouldRejectScd4xMeasurementWithZeroCo2();
void shouldReadScd4xDataReadyFromLowElevenBits();
void shouldShareI2cBusBetweenBh1750AndScd40();
void shouldDecodeScd4xSerialNumberFromThreeWords();
void shouldRejectScd4xSerialNumberWithBadCrc();
void shouldProbeScd4xIdleOnlyAfterRepeatedNotReady();
void shouldIncludeCo2PpmAsIntegerWhenReadingHasCo2();
void shouldOmitCo2PpmWhenReadingHasNoCo2();
void shouldTreatCo2AsValidSensorValue();
void shouldApplyOnlyValidScd4xMeasurementToReading();
void shouldRejectCo2AboveBackendContractRange();

// LED indicator patterns and arbitration (test_led_patterns.cpp)
void shouldKeepLedOffInOffMode();
void shouldKeepLedOnInOnMode();
void shouldBlinkSlowlyWithHalfDutyCycle();
void shouldBlinkIntermittentlyFasterThanSlowBlink();
void shouldPulseSoftlyWithShortOffDips();
void shouldTurnGreenOffOnCriticalFault();
void shouldBlinkGreenSlowlyWhileBooting();
void shouldBlinkGreenIntermittentlyWhenMqttUnavailable();
void shouldKeepGreenOnWhenOperational();
void shouldPulseGreenSoftlyDuringAudioPlayback();
void shouldPrioritizeBootOverAudioPlayback();
void shouldBlinkRedSlowlyOnSensorFault();
void shouldBlinkRedIntermittentlyOnProlongedConnectivityFault();
void shouldPrioritizeCriticalFaultOverOtherRedStates();
void shouldKeepRedOffInNormalOperation();
// OTA core: version, manifest validation, state machine, trigger parser,
// update service orchestration (test_ota.cpp)
void shouldParseValidSemver();
void shouldRejectMalformedVersions();
void shouldOrderVersionsCorrectly();
void shouldAcceptValidManifest();
void shouldRejectTargetMismatch();
void shouldRejectSameOrOlderVersion();
void shouldRejectMalformedSha256();
void shouldRejectNonHttpScheme();
void shouldRejectHttpUrlWhenHttpsIsRequired();
void shouldRejectMissingOrMalformedOtaSignature();
void shouldRejectMissingOrMismatchedOtaKeyId();
void shouldRejectOversizedImage();
void shouldParseValidTriggerPayload();
void shouldParseKeyIdAndSignatureFromTriggerPayload();
void shouldBuildCanonicalOtaMessageWithLowercaseSha256();
void shouldDecodeValidHexAndRejectOddOrNonHexSignature();
void shouldRejectInvalidJsonPayload();
void shouldRejectOversizedPayload();
void shouldWalkHappyPathStates();
void shouldCooldownAfterFailureBeforeAcceptingAgain();
void shouldRejectIllegalTransitions();
void shouldAcceptValidTriggerAndStartDownload();
void shouldRejectTriggerWhenSignatureVerifierIsMissing();
void shouldRejectTriggerWhenSignatureVerificationFailsWithoutStartingDownload();
void shouldRejectTriggerWithStableReason();
void shouldRejectTriggerWhileBusy();
void shouldSignalRebootWhenDownloadCompletes();
void shouldCooldownOnFailureAndRecoverAfterTimeout();
void shouldCooldownWhenUpdaterBeginFails();
void shouldDecideBootConfirmCorrectly();
// Display state machine, face animation, screen content (test_display_logic.cpp)
void shouldShowBootScreenWhileBooting();
void shouldStartRotationOnFaceScreen();
void shouldRotateFromFaceToEnvironmentAfterDwell();
void shouldRotateThroughAllScreensInOrder();
void shouldGiveAlertPriorityOverRotation();
void shouldShowOfflineScreenWhenWifiDrops();
void shouldPreferAlertOverOffline();
void shouldResumeRotationWithoutInstantFlipAfterOverride();
void shouldResolveAvailableExpressionWhenOperational();
void shouldResolveDisconnectedExpressionWhenMqttDown();
void shouldResolvePlayingAudioExpression();
void shouldResolveAttentionExpressionFromRealMotion();
void shouldResolveFaultExpression();
void shouldBlinkNaturally();
void shouldAnimateMouthOnlyWhilePlayingAudio();
void shouldNeverBlinkDuringAttention();
void shouldFormatRealMeasurements();
void shouldShowUnavailableMarkerWhenReadingsMissing();
void shouldShowRadarIdleWhenNoMotion();
// wifi signal policy
void shouldPreferUsableSignalOverHigherPriority();
void shouldUseTheTlsPortWhenTlsIsEnabled();
void shouldKeepThePlaintextPortOnlyWhenTlsIsDisabled();
void shouldNotSendAPlaintextMqttProbeToTheTlsListener();
void shouldDefaultToTheStandardMqttTlsPort();
void shouldKeepOwnerPriorityAmongUsableNetworks();
void shouldKeepPriorityAmongWeakNetworks();
void shouldBreakPriorityTieByRssi();
void shouldNotRoamOnGoodSignal();
void shouldRoamAfterSustainedWeakSignal();
void shouldIgnoreBriefDipsInSignal();
void shouldNotRoamWhileBusy();
void shouldRespectRoamCooldown();
void shouldResetWeakTimerWhenDisconnected();
void shouldPublishLinkOnFirstLoopWithSignalFields();
void shouldPublishLinkOnlyEverySummaryPeriod();
void shouldPublishLinkRightAfterReconnect();
void shouldCountRoamAttempts();
void shouldParseValidDisplayCommand();
void shouldDefaultDisplayDurationAndAcceptClear();
void shouldRejectInvalidDisplayCommands();
void shouldExpireHouseMoodOnItsOwn();
void shouldClearHouseMoodOnCommand();
void shouldExpireHouseMoodAcrossMillisWraparound();
void shouldShowHouseAlertEvenWhileSpeaking();
void shouldKeepFaultsAndDisconnectionAboveHouseMood();
void shouldHoldFaceScreenWhileHouseMoodActive();
void shouldDrawAlertFaceWithoutBlinking();
// presence (spec-lite radar)
void shouldStartEmptyWithoutAnyMotion();
void shouldOccupyImmediatelyOnFirstMotion();
void shouldStayOccupiedBeforeClearWindowEnds();
void shouldReleaseAfterFullWindowWithoutMotion();
void shouldRestartClearWindowOnAnyMotion();
void shouldCountWindowFromLastHighSample();
void shouldCountRisingEdgesNotHighSamples();
void shouldTreatInvalidSampleAsNoMotion();
void shouldReleaseAcrossMillisWraparound();
void shouldPublishPresenceOnFirstLoop();
void shouldPublishImmediatelyOnOccupancyTransition();
void shouldNotRepublishUnchangedPresenceBeforeSummary();
void shouldRetryTransitionAfterReconnect();
void shouldMapDiagnosticStatesToShortLabels();
void shouldBuildDiagnosticsLines();
void shouldNotAlertWhileBooting();
void shouldAlertOnWifiLoss();
void shouldAlertOnMqttLossOnlyWhenWifiUp();
void shouldAlertOnSensorFailures();
void shouldNotAlertWhenEverythingHealthy();
void shouldCapAlertListAtMaximum();
// Display/LED hardware absence (test_display_absence.cpp)
void shouldStayInertWhenOledAbsent();
void shouldReportZeroAddressWhenOledAbsent();
void shouldStayInertWhenLedPinsUnavailable();
void shouldAlertWhenCo2ExceedsThreshold();
void shouldNotAlertWhenCo2AtThreshold();
void shouldAlertWhenTemperatureExceedsThreshold();
void shouldNotInventEnvironmentalDataWhenReadingsMissing();
void shouldResolveRestingExpressionAfterExtendedInactivity();
void shouldPreferAttentionOverResting();
void shouldKeepRestingEyesClosed();

void shouldBuildOfficialMqttTopicWhenRoomAndDeviceAreProvided() {
    std::string topic = buildEnvironmentTopic("bedroom", "esp32-bedroom-01");

    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/environment", topic.c_str());
}

void shouldNotUseDeprecatedMqttTopicFormat() {
    std::string topic = buildEnvironmentTopic("bedroom", "esp32-bedroom-01");

    TEST_ASSERT_NOT_EQUAL(0, topic.compare("home/bedroom/environment"));
}

void shouldBuildPayloadWhenTemperatureAndHumidityAreValid() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.humidityPercentage = 62.5f;
    reading.hasTemperature = true;
    reading.hasHumidity = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-21T20:30:00Z"
    );

    TEST_ASSERT_FALSE(payload.empty());

    JsonDocument document;
    DeserializationError error = deserializeJson(document, payload.c_str());
    TEST_ASSERT_EQUAL(DeserializationError::Ok, error.code());

    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", document["deviceId"]);
    TEST_ASSERT_EQUAL_STRING("bedroom", document["room"]);
    TEST_ASSERT_EQUAL_FLOAT(27.4f, document["temperatureCelsius"]);
    TEST_ASSERT_EQUAL_FLOAT(62.5f, document["humidityPercentage"]);
    TEST_ASSERT_EQUAL_STRING("2026-05-21T20:30:00Z", document["measuredAt"]);
    TEST_ASSERT_TRUE(document["luminosityLux"].isNull());
    TEST_ASSERT_TRUE(document["counter"].isNull());
    TEST_ASSERT_FALSE(payload.find("SEU_WIFI") != std::string::npos);
    TEST_ASSERT_FALSE(payload.find("SUA_SENHA") != std::string::npos);
}

void shouldBuildPayloadWithLuminosityWhenLightReadingIsValid() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.humidityPercentage = 62.5f;
    reading.luminosityLux = 123.0f;
    reading.hasTemperature = true;
    reading.hasHumidity = true;
    reading.hasLuminosity = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-24T12:00:00Z"
    );

    TEST_ASSERT_FALSE(payload.empty());

    JsonDocument document;
    DeserializationError error = deserializeJson(document, payload.c_str());
    TEST_ASSERT_EQUAL(DeserializationError::Ok, error.code());

    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", document["deviceId"]);
    TEST_ASSERT_EQUAL_STRING("bedroom", document["room"]);
    TEST_ASSERT_EQUAL_FLOAT(27.4f, document["temperatureCelsius"]);
    TEST_ASSERT_EQUAL_FLOAT(62.5f, document["humidityPercentage"]);
    TEST_ASSERT_EQUAL_FLOAT(123.0f, document["luminosityLux"]);
    TEST_ASSERT_EQUAL_STRING("2026-05-24T12:00:00Z", document["measuredAt"]);
}

void shouldOmitLuminosityWhenLightReadingIsInvalid() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.hasTemperature = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-24T12:00:00Z"
    );

    JsonDocument document;
    deserializeJson(document, payload.c_str());

    TEST_ASSERT_FALSE(document["temperatureCelsius"].isNull());
    TEST_ASSERT_TRUE(document["luminosityLux"].isNull());
}

void shouldBuildPayloadWithPresenceTrueWhenPresenceDetectedIsNotNull() {
    EnvironmentReading reading;
    reading.presenceDetected = true;
    reading.hasPresence = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-24T12:00:00Z"
    );

    TEST_ASSERT_FALSE(payload.empty());

    JsonDocument document;
    DeserializationError error = deserializeJson(document, payload.c_str());
    TEST_ASSERT_EQUAL(DeserializationError::Ok, error.code());

    TEST_ASSERT_TRUE(document["presenceDetected"].as<bool>());
}

void shouldBuildPayloadWithPresenceFalseWhenPresenceDetectedIsNotNull() {
    EnvironmentReading reading;
    reading.presenceDetected = false;
    reading.hasPresence = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-24T12:00:00Z"
    );

    TEST_ASSERT_FALSE(payload.empty());

    JsonDocument document;
    DeserializationError error = deserializeJson(document, payload.c_str());
    TEST_ASSERT_EQUAL(DeserializationError::Ok, error.code());

    TEST_ASSERT_FALSE(document["presenceDetected"].as<bool>());
}

void shouldOmitPresenceWhenPresenceIsAbsent() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.hasTemperature = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-24T12:00:00Z"
    );

    JsonDocument document;
    deserializeJson(document, payload.c_str());

    TEST_ASSERT_TRUE(document["presenceDetected"].isNull());
}

void shouldOmitTemperatureWhenTemperatureIsInvalid() {
    EnvironmentReading reading;
    reading.humidityPercentage = 62.5f;
    reading.hasHumidity = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-21T20:30:00Z"
    );

    JsonDocument document;
    deserializeJson(document, payload.c_str());

    TEST_ASSERT_TRUE(document["temperatureCelsius"].isNull());
    TEST_ASSERT_FALSE(document["humidityPercentage"].isNull());
}

void shouldOmitHumidityWhenHumidityIsInvalid() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.hasTemperature = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-21T20:30:00Z"
    );

    JsonDocument document;
    deserializeJson(document, payload.c_str());

    TEST_ASSERT_FALSE(document["temperatureCelsius"].isNull());
    TEST_ASSERT_TRUE(document["humidityPercentage"].isNull());
}

void shouldNotBuildPayloadWhenNoSensorValueIsValid() {
    EnvironmentReading reading;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-05-21T20:30:00Z"
    );

    TEST_ASSERT_TRUE(payload.empty());
}

void shouldRejectPublishWhenMeasuredAtIsEmpty() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.hasTemperature = true;

    TEST_ASSERT_FALSE(canBuildEnvironmentPayload(reading, std::string()));
}

void shouldIncludeMeasuredAtWhenTimestampIsAvailable() {
    std::string measuredAt = formatUtcIsoUtc(1779395400);

    TEST_ASSERT_FALSE(measuredAt.empty());
    TEST_ASSERT_TRUE(measuredAt.back() == 'Z');
}

void shouldPublishWhenReadingAndTimestampAreValid() {
    FakeMqttClient client;
    MqttPublisher publisher(client, "bedroom", "esp32-bedroom-01", "192.168.1.200", 1883);

    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.humidityPercentage = 62.5f;
    reading.hasTemperature = true;
    reading.hasHumidity = true;

    bool published = publisher.publishEnvironment(reading, std::string("2026-05-21T20:30:00Z"));

    TEST_ASSERT_TRUE(published);
    TEST_ASSERT_EQUAL(1, client.publishCalls);
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/environment", client.lastTopic.c_str());
    TEST_ASSERT_TRUE(client.lastPayload.find("\"deviceId\":\"esp32-bedroom-01\"") != std::string::npos);
}

void shouldNotPublishWhenReadingIsInvalid() {
    FakeMqttClient client;
    MqttPublisher publisher(client, "bedroom", "esp32-bedroom-01", "192.168.1.200", 1883);

    EnvironmentReading reading;

    bool published = publisher.publishEnvironment(reading, std::string("2026-05-21T20:30:00Z"));

    TEST_ASSERT_FALSE(published);
    TEST_ASSERT_EQUAL(0, client.publishCalls);
}

void shouldNotPublishWhenTimestampIsEmpty() {
    FakeMqttClient client;
    MqttPublisher publisher(client, "bedroom", "esp32-bedroom-01", "192.168.1.200", 1883);

    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.hasTemperature = true;

    bool published = publisher.publishEnvironment(reading, std::string());

    TEST_ASSERT_FALSE(published);
    TEST_ASSERT_EQUAL(0, client.publishCalls);
}

void shouldPublishToOfficialEnvironmentTopic() {
    FakeMqttClient client;
    MqttPublisher publisher(client, "bedroom", "esp32-bedroom-01", "192.168.1.200", 1883);

    EnvironmentReading reading;
    reading.temperatureCelsius = 27.4f;
    reading.hasTemperature = true;

    bool published = publisher.publishEnvironment(reading, std::string("2026-05-21T20:30:00Z"));

    TEST_ASSERT_TRUE(published);
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/environment", client.lastTopic.c_str());
}

void shouldBuildAudioCommandAndStatusTopics() {
    TEST_ASSERT_EQUAL_STRING(
        "home/bedroom/esp32-bedroom-01/audio/command",
        buildAudioCommandTopic("bedroom", "esp32-bedroom-01").c_str()
    );
    TEST_ASSERT_EQUAL_STRING(
        "home/bedroom/esp32-bedroom-01/audio/status",
        buildAudioStatusTopic("bedroom", "esp32-bedroom-01").c_str()
    );
}

void shouldSubscribeAudioCommandTopicAfterMqttConnect() {
    FakeMqttClient client;
    MqttPublisher publisher(client, "bedroom", "esp32-bedroom-01", "192.168.1.200", 1883);

    publisher.setAudioCommandTopic("home/bedroom/esp32-bedroom-01/audio/command");
    publisher.connect();

    TEST_ASSERT_EQUAL(1, client.subscribeCalls);
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/audio/command", client.lastSubscription.c_str());
}

void shouldConnectAnonymouslyWhenNoMqttCredentialsAreConfigured() {
    FakeMqttClient client;
    MqttPublisher publisher(client, "bedroom", "esp32-bedroom-01", "192.168.1.200", 1883);

    publisher.connect();

    TEST_ASSERT_EQUAL(1, client.connectCalls);
    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", client.lastClientId.c_str());
    TEST_ASSERT_FALSE(client.lastConnectHadCredentials);
}

void shouldConnectWithConfiguredMqttCredentials() {
    FakeMqttClient client;
    MqttPublisher publisher(client, "bedroom", "esp32-bedroom-01", "192.168.1.200", 1883);

    publisher.setCredentials("esp32-bedroom-01", "fake-value-for-native-test");
    publisher.connect();

    TEST_ASSERT_TRUE(client.lastConnectHadCredentials);
    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", client.lastUsername.c_str());
    TEST_ASSERT_EQUAL_STRING("fake-value-for-native-test", client.lastPassword.c_str());
}

void shouldTreatIncompleteMqttCredentialsAsAnonymous() {
    FakeMqttClient client;
    MqttPublisher publisher(client, "bedroom", "esp32-bedroom-01", "192.168.1.200", 1883);

    publisher.setCredentials("esp32-bedroom-01", "");
    publisher.connect();

    TEST_ASSERT_FALSE(client.lastConnectHadCredentials);
}

void shouldRecognizeOnlyCompleteMqttCredentials() {
    TEST_ASSERT_TRUE(hasMqttCredentials("esp32-bedroom-01", "x"));
    TEST_ASSERT_FALSE(hasMqttCredentials("", "x"));
    TEST_ASSERT_FALSE(hasMqttCredentials("esp32-bedroom-01", ""));
    TEST_ASSERT_FALSE(hasMqttCredentials(nullptr, "x"));
    TEST_ASSERT_FALSE(hasMqttCredentials("esp32-bedroom-01", nullptr));
}

void shouldParseValidPlayAudioUrlCommand() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"commandId\":\"cmd-1\",\"type\":\"play_audio_url\",\"audioUrl\":\"http://192.168.0.10:8080/audio/msg.wav\",\"format\":\"wav\",\"volume\":70,\"expiresAt\":\"2026-05-31T23:59:00Z\",\"requestedAt\":\"2026-05-31T23:50:00Z\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_TRUE(result.ok);
    TEST_ASSERT_EQUAL_STRING("cmd-1", result.command.commandId.c_str());
    TEST_ASSERT_EQUAL(AudioCommandType::PlayAudioUrl, result.command.type);
    TEST_ASSERT_EQUAL(70, result.command.volume);
}

void shouldParsePlayAudioUrlRequestIdAlias() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"requestId\":\"audio-test-001\",\"type\":\"play_audio_url\",\"audioUrl\":\"http://192.168.0.10:8080/api/audio/messages/test-001.wav\",\"format\":\"wav\",\"volume\":20,\"expiresAt\":\"2026-05-31T23:59:00Z\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_TRUE(result.ok);
    TEST_ASSERT_EQUAL_STRING("audio-test-001", result.command.commandId.c_str());
    TEST_ASSERT_EQUAL_STRING("http://192.168.0.10:8080/api/audio/messages/test-001.wav", result.command.audioUrl.c_str());
}

void shouldRejectUnsupportedPlayAudioUrlFormat() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"commandId\":\"cmd-1\",\"type\":\"play_audio_url\",\"audioUrl\":\"http://192.168.0.10:8080/audio/msg.mp3\",\"format\":\"mp3\",\"expiresAt\":\"2026-05-31T23:59:00Z\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("unsupported_audio_format", result.reason.c_str());
}

void shouldRejectAudioCommandWithoutCommandId() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"type\":\"play_tone\",\"frequencyHz\":880,\"durationMs\":500}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("missing_command_id", result.reason.c_str());
}

void shouldRejectUnknownAudioCommandType() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"commandId\":\"cmd-1\",\"type\":\"dance\"}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("unknown_command_type", result.reason.c_str());
}

void shouldRejectAudioVolumeBelowMinimum() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"commandId\":\"cmd-1\",\"type\":\"set_volume\",\"volume\":-1}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("invalid_volume", result.reason.c_str());
}

void shouldRejectAudioVolumeAboveMaximum() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"commandId\":\"cmd-1\",\"type\":\"set_volume\",\"volume\":101}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("invalid_volume", result.reason.c_str());
}

void shouldRejectInvalidAudioJson() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{", "2026-05-31T23:50:01Z");

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("invalid_json", result.reason.c_str());
}

void shouldRejectInvalidToneFrequency() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"commandId\":\"cmd-1\",\"type\":\"play_tone\",\"frequencyHz\":10,\"durationMs\":500}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("invalid_frequency", result.reason.c_str());
}

void shouldRejectInvalidToneDuration() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"commandId\":\"cmd-1\",\"type\":\"play_tone\",\"frequencyHz\":880,\"durationMs\":0}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("invalid_duration", result.reason.c_str());
}

void shouldRejectHttpsAudioUrl() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"commandId\":\"cmd-1\",\"type\":\"play_audio_url\",\"audioUrl\":\"https://192.168.0.10/audio.mp3\",\"expiresAt\":\"2026-05-31T23:59:00Z\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("public_or_invalid_audio_url", result.reason.c_str());
}

void shouldAcceptLocalAudioStreamCommand() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"commandId\":\"cmd-stream\",\"type\":\"play_audio_stream\",\"streamUrl\":\"http://10.0.0.8:8080/audio/stream/session-001\",\"volume\":40,\"expiresAt\":\"2026-05-31T23:59:00Z\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_TRUE(result.ok);
    TEST_ASSERT_EQUAL(AudioCommandType::PlayAudioStream, result.command.type);
    TEST_ASSERT_EQUAL_STRING("http://10.0.0.8:8080/audio/stream/session-001", result.command.streamUrl.c_str());
}

void shouldRejectStreamWithoutExpiresAt() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"commandId\":\"cmd-stream\",\"type\":\"play_audio_stream\",\"streamUrl\":\"http://10.0.0.8:8080/audio/stream/session-001\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("missing_expires_at", result.reason.c_str());
}

void shouldRejectPublicAudioUrl() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"commandId\":\"cmd-1\",\"type\":\"play_audio_url\",\"audioUrl\":\"http://example.com/audio.mp3\",\"expiresAt\":\"2026-05-31T23:59:00Z\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("public_or_invalid_audio_url", result.reason.c_str());
}

void shouldRejectUrlWithoutHost() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"commandId\":\"cmd-1\",\"type\":\"play_audio_url\",\"audioUrl\":\"http:///audio.mp3\",\"expiresAt\":\"2026-05-31T23:59:00Z\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("public_or_invalid_audio_url", result.reason.c_str());
}

void shouldRejectExpiredAudioCommand() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse(
        "{\"commandId\":\"cmd-1\",\"type\":\"play_audio_url\",\"audioUrl\":\"http://192.168.0.10/audio.mp3\",\"expiresAt\":\"2026-05-31T23:40:00Z\"}",
        "2026-05-31T23:50:01Z"
    );

    TEST_ASSERT_FALSE(result.ok);
    TEST_ASSERT_EQUAL_STRING("expired_command", result.reason.c_str());
}

void shouldAcceptSupportedWavPcmHeader() {
    const uint8_t wav[] = {
        'R','I','F','F', 40,0,0,0, 'W','A','V','E',
        'f','m','t',' ', 16,0,0,0,
        1,0,
        1,0,
        0x80,0x3E,0,0,
        0x00,0x7D,0,0,
        2,0,
        16,0,
        'd','a','t','a', 4,0,0,0,
        0,0, 0,0
    };
    WavPcmInfo info;

    TEST_ASSERT_TRUE(parseWavPcmHeader(wav, sizeof(wav), info));
    TEST_ASSERT_EQUAL(16000, info.sampleRateHz);
    TEST_ASSERT_EQUAL(1, info.channels);
    TEST_ASSERT_EQUAL(16, info.bitsPerSample);
    TEST_ASSERT_EQUAL(4, info.dataBytes);
}

void shouldRejectUnsupportedStereoWavHeader() {
    const uint8_t wav[] = {
        'R','I','F','F', 40,0,0,0, 'W','A','V','E',
        'f','m','t',' ', 16,0,0,0,
        1,0,
        2,0,
        0x80,0x3E,0,0,
        0x00,0xFA,0,0,
        4,0,
        16,0,
        'd','a','t','a', 4,0,0,0,
        0,0, 0,0
    };
    WavPcmInfo info;

    TEST_ASSERT_FALSE(parseWavPcmHeader(wav, sizeof(wav), info));
}

void shouldAcceptStopAudioCommand() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"commandId\":\"cmd-1\",\"type\":\"stop_audio\",\"requestedAt\":\"2026-05-31T23:50:00Z\"}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_TRUE(result.ok);
    TEST_ASSERT_EQUAL(AudioCommandType::StopAudio, result.command.type);
}

void shouldAcceptSetVolumeCommand() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"commandId\":\"cmd-1\",\"type\":\"set_volume\",\"volume\":60}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_TRUE(result.ok);
    TEST_ASSERT_EQUAL(AudioCommandType::SetVolume, result.command.type);
    TEST_ASSERT_EQUAL(60, result.command.volume);
}

void shouldAcceptPlayToneCommand() {
    AudioCommandParser parser;
    AudioCommandParseResult result = parser.parse("{\"commandId\":\"cmd-1\",\"type\":\"play_tone\",\"frequencyHz\":880,\"durationMs\":500,\"volume\":40}", "2026-05-31T23:50:01Z");

    TEST_ASSERT_TRUE(result.ok);
    TEST_ASSERT_EQUAL(AudioCommandType::PlayTone, result.command.type);
    TEST_ASSERT_EQUAL(880, result.command.frequencyHz);
}

void shouldEnqueueAudioCommand() {
    AudioPlaybackQueue queue;
    AudioCommand command;
    command.commandId = "cmd-1";

    TEST_ASSERT_TRUE(queue.enqueue(command));
    TEST_ASSERT_EQUAL(1, queue.size());
}

void shouldRejectFullAudioQueue() {
    AudioPlaybackQueue queue;
    AudioCommand command;
    command.commandId = "cmd";

    for (int i = 0; i < AUDIO_QUEUE_CAPACITY; ++i) {
        TEST_ASSERT_TRUE(queue.enqueue(command));
    }

    TEST_ASSERT_FALSE(queue.enqueue(command));
}

void shouldRespectHighPriorityAudioCommand() {
    AudioPlaybackQueue queue;
    AudioCommand normal;
    normal.commandId = "normal";
    normal.priority = AudioPriority::Normal;
    AudioCommand high;
    high.commandId = "high";
    high.priority = AudioPriority::High;

    queue.enqueue(normal);
    queue.enqueue(high);

    AudioCommand next;
    TEST_ASSERT_TRUE(queue.dequeue(next));
    TEST_ASSERT_EQUAL_STRING("high", next.commandId.c_str());
}

void shouldClearAudioQueueOnInterruptFlow() {
    AudioPlaybackQueue queue;
    AudioCommand command;
    command.commandId = "cmd";
    command.interruptCurrent = true;

    queue.enqueue(command);
    queue.clear();

    TEST_ASSERT_TRUE(queue.isEmpty());
}

void shouldPreserveFifoForSamePriorityAudioCommands() {
    AudioPlaybackQueue queue;
    AudioCommand first;
    first.commandId = "first";
    first.priority = AudioPriority::Normal;
    AudioCommand second;
    second.commandId = "second";
    second.priority = AudioPriority::Normal;

    TEST_ASSERT_TRUE(queue.enqueue(first));
    TEST_ASSERT_TRUE(queue.enqueue(second));

    AudioCommand next;
    TEST_ASSERT_TRUE(queue.dequeue(next));
    TEST_ASSERT_EQUAL_STRING("first", next.commandId.c_str());
    TEST_ASSERT_TRUE(queue.dequeue(next));
    TEST_ASSERT_EQUAL_STRING("second", next.commandId.c_str());
}

void shouldNotLoseQueueStateAfterRejectedAudioCommand() {
    AudioPlaybackQueue queue;
    AudioCommand command;
    command.commandId = "cmd";

    for (int i = 0; i < AUDIO_QUEUE_CAPACITY; ++i) {
        TEST_ASSERT_TRUE(queue.enqueue(command));
    }

    TEST_ASSERT_FALSE(queue.enqueue(command));
    TEST_ASSERT_EQUAL(AUDIO_QUEUE_CAPACITY, queue.size());
}

void shouldPublishAcceptedAudioStatus() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");

    TEST_ASSERT_TRUE(publisher.publishStatus(
        "cmd-1",
        "accepted",
        "Audio command accepted",
        "2026-05-31T23:50:01Z"
    ));
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/audio/status", client.lastTopic.c_str());
    assertAudioStatusPayload(
        client.lastPayload,
        "accepted",
        "cmd-1",
        "Audio command accepted",
        "2026-05-31T23:50:01Z"
    );
}

void shouldPublishPlayingAudioStatus() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");

    TEST_ASSERT_TRUE(publisher.publishStatus(
        "cmd-1",
        "playing",
        "Audio playback started",
        "2026-05-31T23:50:01Z"
    ));
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/audio/status", client.lastTopic.c_str());
    assertAudioStatusPayload(
        client.lastPayload,
        "playing",
        "cmd-1",
        "Audio playback started",
        "2026-05-31T23:50:01Z"
    );
}

void shouldPublishCompletedAudioStatus() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");

    TEST_ASSERT_TRUE(publisher.publishStatus(
        "cmd-1",
        "completed",
        "Audio playback completed",
        "2026-05-31T23:50:02Z"
    ));
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/audio/status", client.lastTopic.c_str());
    assertAudioStatusPayload(
        client.lastPayload,
        "completed",
        "cmd-1",
        "Audio playback completed",
        "2026-05-31T23:50:02Z"
    );
}

void shouldPublishStoppedAudioStatus() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");

    TEST_ASSERT_TRUE(publisher.publishStatus(
        "cmd-1",
        "stopped",
        "Audio playback stopped",
        "2026-05-31T23:50:03Z"
    ));
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/audio/status", client.lastTopic.c_str());
    assertAudioStatusPayload(
        client.lastPayload,
        "stopped",
        "cmd-1",
        "Audio playback stopped",
        "2026-05-31T23:50:03Z"
    );
}

void shouldPublishRejectedAudioStatus() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");

    TEST_ASSERT_TRUE(publisher.publishStatus(
        "cmd-1",
        "rejected",
        "Command expired",
        "2026-05-31T23:50:01Z",
        "expired_command"
    ));
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/audio/status", client.lastTopic.c_str());
    assertAudioStatusPayload(
        client.lastPayload,
        "rejected",
        "cmd-1",
        "Command expired",
        "2026-05-31T23:50:01Z",
        "expired_command"
    );
}

void shouldPublishFailedAudioStatus() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");

    TEST_ASSERT_TRUE(publisher.publishStatus(
        "cmd-1",
        "failed",
        "Could not open local audio stream",
        "2026-05-31T23:50:01Z",
        "audio_url_unreachable"
    ));
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/audio/status", client.lastTopic.c_str());
    assertAudioStatusPayload(
        client.lastPayload,
        "failed",
        "cmd-1",
        "Could not open local audio stream",
        "2026-05-31T23:50:01Z",
        "audio_url_unreachable"
    );
}

void shouldKeepI2sDriverQuietUntilPlaybackCommand() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");
    AudioPlaybackQueue queue;
    MockAudioOutputDriver driver;
    AudioPlaybackService service(driver, publisher, queue);

    TEST_ASSERT_TRUE(service.begin());
    TEST_ASSERT_EQUAL(0, driver.beginCalls);
    TEST_ASSERT_EQUAL(0, driver.toneCalls);
}

void shouldRunAudioPlaybackFlowWithoutHardware() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");
    AudioPlaybackQueue queue;
    MockAudioOutputDriver driver;
    driver.completeOnLoop = true;
    AudioPlaybackService service(driver, publisher, queue);

    TEST_ASSERT_TRUE(service.begin());
    TEST_ASSERT_EQUAL(0, driver.beginCalls);

    AudioCommand command;
    command.commandId = "cmd-tone";
    command.type = AudioCommandType::PlayTone;
    command.frequencyHz = 880;
    command.durationMs = 500;
    command.volume = 40;

    service.submit(command, "2026-05-31T23:50:01Z", 1000);

    TEST_ASSERT_EQUAL(1, driver.beginCalls);
    TEST_ASSERT_EQUAL(1, driver.toneCalls);
    TEST_ASSERT_EQUAL(880, driver.lastFrequencyHz);
    TEST_ASSERT_EQUAL(40, driver.lastVolume);
    TEST_ASSERT_TRUE(client.lastPayload.find("\"state\":\"playing\"") != std::string::npos);

    service.loop("2026-05-31T23:50:02Z", 1600);

    TEST_ASSERT_TRUE(client.lastPayload.find("\"state\":\"completed\"") != std::string::npos);
}

void shouldStartAudioUrlPlaybackThroughDriver() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");
    AudioPlaybackQueue queue;
    MockAudioOutputDriver driver;
    AudioPlaybackService service(driver, publisher, queue);

    TEST_ASSERT_TRUE(service.begin());

    AudioCommand command;
    command.commandId = "cmd-url";
    command.type = AudioCommandType::PlayAudioUrl;
    command.audioUrl = "http://192.168.0.10:8080/api/audio/messages/test-001.wav";
    command.format = "wav";
    command.volume = 20;

    service.submit(command, "2026-05-31T23:50:01Z", 1000);

    TEST_ASSERT_EQUAL(1, driver.beginCalls);
    TEST_ASSERT_EQUAL(1, driver.urlCalls);
    TEST_ASSERT_EQUAL_STRING("http://192.168.0.10:8080/api/audio/messages/test-001.wav", driver.lastUrl.c_str());
    TEST_ASSERT_EQUAL(20, driver.lastVolume);
    TEST_ASSERT_TRUE(client.lastPayload.find("\"state\":\"playing\"") != std::string::npos);
}

void shouldAllowSecondAudioUrlAfterFirstCompletesBetweenLoops() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");
    AudioPlaybackQueue queue;
    MockAudioOutputDriver driver;
    AudioPlaybackService service(driver, publisher, queue);

    TEST_ASSERT_TRUE(service.begin());

    AudioCommand first;
    first.commandId = "cmd-url-1";
    first.type = AudioCommandType::PlayAudioUrl;
    first.audioUrl = "http://192.168.0.10:8080/api/audio/messages/test-001.wav";
    first.format = "wav";
    first.volume = 20;

    service.submit(first, "2026-05-31T23:50:01Z", 1000);
    TEST_ASSERT_EQUAL(1, driver.urlCalls);

    driver.playing = false;
    service.loop("2026-05-31T23:50:02Z", 2000);
    TEST_ASSERT_TRUE(client.lastPayload.find("\"state\":\"completed\"") != std::string::npos);

    AudioCommand second;
    second.commandId = "cmd-url-2";
    second.type = AudioCommandType::PlayAudioUrl;
    second.audioUrl = "http://192.168.0.10:8080/api/audio/messages/test-002.wav";
    second.format = "wav";
    second.volume = 20;

    service.submit(second, "2026-05-31T23:50:03Z", 3000);

    TEST_ASSERT_EQUAL(2, driver.urlCalls);
    TEST_ASSERT_EQUAL_STRING("http://192.168.0.10:8080/api/audio/messages/test-002.wav", driver.lastUrl.c_str());
    TEST_ASSERT_TRUE(client.lastPayload.find("\"state\":\"playing\"") != std::string::npos);
}

void shouldRejectAudioPlaybackWhenDriverCannotStart() {
    FakeMqttClient client;
    client.connectedValue = true;
    AudioStatusPublisher publisher(client, "bedroom", "esp32-bedroom-01");
    AudioPlaybackQueue queue;
    MockAudioOutputDriver driver;
    driver.startResult = false;
    AudioPlaybackService service(driver, publisher, queue);

    TEST_ASSERT_TRUE(service.begin());

    AudioCommand command;
    command.commandId = "cmd-tone";
    command.type = AudioCommandType::PlayTone;
    command.frequencyHz = 880;
    command.durationMs = 500;

    service.submit(command, "2026-05-31T23:50:01Z", 1000);

    TEST_ASSERT_TRUE(client.lastPayload.find("\"state\":\"failed\"") != std::string::npos);
    TEST_ASSERT_TRUE(client.lastPayload.find("\"reason\":\"audio_playback_unavailable\"") != std::string::npos);
}

void shouldBuildPayloadWithIpAddressWhenValidIpIsProvided() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 24.8f;
    reading.humidityPercentage = 61.2f;
    reading.hasTemperature = true;
    reading.hasHumidity = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-06-07T18:30:00Z",
        "192.168.15.42"
    );

    TEST_ASSERT_FALSE(payload.empty());

    JsonDocument document;
    DeserializationError error = deserializeJson(document, payload.c_str());
    TEST_ASSERT_EQUAL(DeserializationError::Ok, error.code());

    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", document["deviceId"]);
    TEST_ASSERT_EQUAL_STRING("bedroom", document["room"]);
    TEST_ASSERT_EQUAL_FLOAT(24.8f, document["temperatureCelsius"]);
    TEST_ASSERT_EQUAL_FLOAT(61.2f, document["humidityPercentage"]);
    TEST_ASSERT_EQUAL_STRING("2026-06-07T18:30:00Z", document["measuredAt"]);
    TEST_ASSERT_EQUAL_STRING("192.168.15.42", document["ipAddress"]);
}

void shouldOmitIpAddressWhenEmptyIpIsProvided() {
    EnvironmentReading reading;
    reading.temperatureCelsius = 24.8f;
    reading.humidityPercentage = 61.2f;
    reading.hasTemperature = true;
    reading.hasHumidity = true;

    std::string payload = buildEnvironmentPayloadJson(
        reading,
        "bedroom",
        "esp32-bedroom-01",
        "2026-06-07T18:30:00Z",
        ""
    );

    TEST_ASSERT_FALSE(payload.empty());

    JsonDocument document;
    DeserializationError error = deserializeJson(document, payload.c_str());
    TEST_ASSERT_EQUAL(DeserializationError::Ok, error.code());

    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", document["deviceId"]);
    TEST_ASSERT_EQUAL_STRING("bedroom", document["room"]);
    TEST_ASSERT_EQUAL_FLOAT(24.8f, document["temperatureCelsius"]);
    TEST_ASSERT_EQUAL_FLOAT(61.2f, document["humidityPercentage"]);
    TEST_ASSERT_EQUAL_STRING("2026-06-07T18:30:00Z", document["measuredAt"]);
    TEST_ASSERT_TRUE(document["ipAddress"].isNull());
}

// ---- Notification sound logic tests (test_notification_logic.cpp) ----
void shouldHaveSdMelodyShapes();
void shouldFireOnBootCompletionEdge();
void shouldFireAlertEnvOnlyOnEdge();
void shouldNotFireBeforeBootCompletes();
void shouldRespectAlertEnvCooldownOnOscillation();
void shouldFireConnectivityLostAndRecovered();
void shouldPickHighestPriorityWhenMultipleEdges();
void shouldComputeQuietWindowCorrectly();
void shouldHandleWraparoundWindow();
void shouldBlockEverythingInsideQuietWindow();
void shouldAllowEverythingOutsideQuietWhenTimeKnown();
void shouldSuppressLowPriorityWhenTimeUnknown();
void shouldHaveCooldownsPerSdd();

// ---- MQTT LAN broker discovery tests (test_mqtt_discovery.cpp) ----
void shouldBuildAnonymousMqttProbeWithoutCredentials();
void shouldAcceptValidMqttProbeConnackAndRejectNonMqttBytes();
void shouldValidatePrivateSlash24SubnetsAndRejectPublicOrWideMasks();
void shouldScanSlash24InBatchesSkipSelfIpAndResolveSingleBroker();
void shouldFailClosedWithoutConnectingWhenMultipleBrokersRespondOnSubnet();
void shouldFallbackFromStaleConfiguredIpToSubnetScanAndPersistNewHost();
void shouldConnectDirectlyViaCachedNvsHostBeforeScanningWhenConfiguredIpIsStale();
void shouldSupportAutoTokenWithoutTryingLiteralConfiguredHost();
void shouldNotPersistDiscoveredHostWhenAuthenticatedConnectFails();
void shouldRespectRetryCooldownAndDisableScanWhenAutoDiscoveryFlagIsFalse();

void shouldGenerateDistinctBootIdsAcrossBoots();
void shouldGenerateUniqueBootIdsAcrossManyBoots();
void shouldFormatBootIdAsLowercaseHexOf16Chars();
void shouldStartSequenceAtOneAndIncrementMonotonically();
void shouldRestartSequenceOnNewBoot();
void shouldExposeStableDeviceIdentityWithoutSecrets();
void shouldExposeNonEmptyFirmwareVersion();
void shouldNotEmbedCommitIdWhenBuildFlagIsAbsent();
void shouldSerializeEventWithFullV2Envelope();
void shouldIncrementSequenceAcrossDrainedEvents();
void shouldRouteByLevelToErrorsOrLogsTopic();
void shouldRedactSecretsFromEventMessageBeforeFanOut();
void shouldNotLeakSecretsThroughComponentOrCode();
void shouldDropAndCountWhenQueueIsFull();
void shouldCountMqttSinkFailureLocallyWithoutRecursionOrBlocking();
void shouldMergeRepeatedEventsIntoRepeatCount();
void shouldNotMergeEventsWithDifferentCodesOrLevels();
void shouldTruncateOversizedMessageToFit512BytePayload();
void shouldDrainAtMostMaxRecordsPerLoopPass();
void shouldIncludeOccurredAtOnlyWhenTimeSynchronized();
void shouldFanOutSingleEventToAllRegisteredSinks();
void shouldNeverProducePayloadLargerThan512BytesWithMaximalFields();
void shouldStoreOfferedRecordsWithinByteBudget();
void shouldEvictOldestNonCriticalWhenOverBudget();
void shouldNeverEvictCriticalToAcceptNonCritical();
void shouldEvictOldestCriticalWhenCriticalArrivesAtAllCriticalFullRing();
void shouldKeepDroppedTotalMonotonicWithinBoot();
void shouldDropIncomingWhenSingleRecordExceedsEntireBudget();
void shouldReplayOldestFirstWithReplayTrueAndOriginalSequence();
void shouldKeepEntryWhenReplayPublishFailsAndNotDuplicateOnRetry();
void shouldNotAttemptReplayWhenMqttDisconnected();
void shouldBoundReplayBatchPerPass();
void shouldRouteReplayToOriginalLevelTopic();
void shouldAccountBytesIncludingPerEntryOverhead();
void shouldDoubleBackoffFromOneSecondBase();
void shouldCapBackoffAtThirtySeconds();
void shouldApplyJitterWithinTwentyPercentDeterministically();
void shouldDecorrelateJitterPerDevice();
void shouldResolveHealthyWhenNoFaults();
void shouldResolveDegradedOnSensorFault();
void shouldResolveDegradedOnMqttLossWithWifiUp();
void shouldResolveOperationRunningInV1();
void shouldPublishHeartbeatWithFullEnvelopeAndIndependentFields();
void shouldPublishHeartbeatEvery15SecondsNotFaster();
void shouldNotPublishHeartbeatWhenMqttDisconnected();
void shouldReflectDegradedHealthInHeartbeat();
void shouldSuppressImmediateRetryAfterFailedHeartbeatPublish();
void shouldResumeNormalCadenceAfterSuccessfulHeartbeatRetry();
void shouldReportTimeSynchronizedFalseBeforeNtpSync();
void shouldReportTimeSynchronizedTrueAfterNtpSync();
void shouldNotEmitOnFirstWifiObservation();
void shouldEmitWifiConnectedAndDisconnectedOnTransitions();
void shouldEmitMqttDisconnectedWithErrno();
void shouldBuildSensorTransitionEventWithStates();
void shouldEscalateSensorTransitionToErrorWhenFailed();
void shouldBuildOnlineAvailabilityWithUptimeAndCause();
void shouldBuildLwtPayloadOfflineWithoutUptime();
void shouldConsumeDistinctSequencesAcrossPayloadTypes();
void shouldPublishOnlineAvailabilityRetainedOnConnect();
void shouldStartInInitializing();
void shouldBecomeHealthyOnFirstValidObservation();
void shouldStayHealthyBelowErrorThreshold();
void shouldDegradeAtErrorThresholdAndKeepLastValidUptime();
void shouldRecoverToHealthyOnValidAfterDegraded();
void shouldDegradeFromInitializingWhenSensorNeverWorked();
void shouldEnterRecoveringOnAdapterRecoveryAttempt();
void shouldFailAfterRecoveryBudgetExhausted();
void shouldSelfHealFromFailedOnValidObservation();
void shouldStayDisabledRegardlessOfObservations();
void shouldTreatWarmupDataNotReadyAsNeutral();
void shouldTreatPostWarmupDataNotReadyAsError();
void shouldTreatValidReadAsValid();
void shouldTreatIdleRestartAsRecoveryAttempt();
void shouldPublishSensorHealthOnStateChange();
void shouldSuppressDataNotReadyWithinPostRestartWindow();
void shouldMapAllEsp32ResetReasonsToStableNames();
void shouldNeverCrashOrReturnEmptyOnUnknownCodes();
void shouldClassifyBrownoutAndPowerOnForOperators();
void shouldIncrementBootCounterAcrossResetsButResetOnPowerOn();
void shouldFormatBootEventSuffixWithCauseAndCount();
void shouldNotSuppressDataNotReadyAfterPostRestartWindowExpires();
void shouldNotSuppressDataNotReadyWithoutAnyRestartAfterBootWarmup();
void shouldKeepValidReadingsValidInsidePostRestartWindow();
void shouldNotSuppressFailedRestartAsWindow();
void shouldNotRepublishUnchangedStateBeforeSummaryWindow();
void shouldPublishSummaryAtSixtySecondsEvenUnchanged();
void shouldIncludeCountersAndErrorCodeWhenDegraded();





int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(shouldGenerateDistinctBootIdsAcrossBoots);
    RUN_TEST(shouldGenerateUniqueBootIdsAcrossManyBoots);
    RUN_TEST(shouldFormatBootIdAsLowercaseHexOf16Chars);
    RUN_TEST(shouldStartSequenceAtOneAndIncrementMonotonically);
    RUN_TEST(shouldRestartSequenceOnNewBoot);
    RUN_TEST(shouldExposeStableDeviceIdentityWithoutSecrets);
    RUN_TEST(shouldExposeNonEmptyFirmwareVersion);
    RUN_TEST(shouldNotEmbedCommitIdWhenBuildFlagIsAbsent);
    RUN_TEST(shouldSerializeEventWithFullV2Envelope);
    RUN_TEST(shouldIncrementSequenceAcrossDrainedEvents);
    RUN_TEST(shouldRouteByLevelToErrorsOrLogsTopic);
    RUN_TEST(shouldRedactSecretsFromEventMessageBeforeFanOut);
    RUN_TEST(shouldNotLeakSecretsThroughComponentOrCode);
    RUN_TEST(shouldDropAndCountWhenQueueIsFull);
    RUN_TEST(shouldCountMqttSinkFailureLocallyWithoutRecursionOrBlocking);
    RUN_TEST(shouldMergeRepeatedEventsIntoRepeatCount);
    RUN_TEST(shouldNotMergeEventsWithDifferentCodesOrLevels);
    RUN_TEST(shouldTruncateOversizedMessageToFit512BytePayload);
    RUN_TEST(shouldDrainAtMostMaxRecordsPerLoopPass);
    RUN_TEST(shouldIncludeOccurredAtOnlyWhenTimeSynchronized);
    RUN_TEST(shouldFanOutSingleEventToAllRegisteredSinks);
    RUN_TEST(shouldNeverProducePayloadLargerThan512BytesWithMaximalFields);
    RUN_TEST(shouldStoreOfferedRecordsWithinByteBudget);
    RUN_TEST(shouldEvictOldestNonCriticalWhenOverBudget);
    RUN_TEST(shouldNeverEvictCriticalToAcceptNonCritical);
    RUN_TEST(shouldEvictOldestCriticalWhenCriticalArrivesAtAllCriticalFullRing);
    RUN_TEST(shouldKeepDroppedTotalMonotonicWithinBoot);
    RUN_TEST(shouldDropIncomingWhenSingleRecordExceedsEntireBudget);
    RUN_TEST(shouldReplayOldestFirstWithReplayTrueAndOriginalSequence);
    RUN_TEST(shouldKeepEntryWhenReplayPublishFailsAndNotDuplicateOnRetry);
    RUN_TEST(shouldNotAttemptReplayWhenMqttDisconnected);
    RUN_TEST(shouldBoundReplayBatchPerPass);
    RUN_TEST(shouldRouteReplayToOriginalLevelTopic);
    RUN_TEST(shouldAccountBytesIncludingPerEntryOverhead);    RUN_TEST(shouldDoubleBackoffFromOneSecondBase);
    RUN_TEST(shouldCapBackoffAtThirtySeconds);
    RUN_TEST(shouldApplyJitterWithinTwentyPercentDeterministically);
    RUN_TEST(shouldDecorrelateJitterPerDevice);
    RUN_TEST(shouldResolveHealthyWhenNoFaults);
    RUN_TEST(shouldResolveDegradedOnSensorFault);
    RUN_TEST(shouldResolveDegradedOnMqttLossWithWifiUp);
    RUN_TEST(shouldResolveOperationRunningInV1);
    RUN_TEST(shouldPublishHeartbeatWithFullEnvelopeAndIndependentFields);
    RUN_TEST(shouldPublishHeartbeatEvery15SecondsNotFaster);
    RUN_TEST(shouldNotPublishHeartbeatWhenMqttDisconnected);
    RUN_TEST(shouldReflectDegradedHealthInHeartbeat);
    RUN_TEST(shouldSuppressImmediateRetryAfterFailedHeartbeatPublish);
    RUN_TEST(shouldResumeNormalCadenceAfterSuccessfulHeartbeatRetry);
    RUN_TEST(shouldReportTimeSynchronizedFalseBeforeNtpSync);
    RUN_TEST(shouldReportTimeSynchronizedTrueAfterNtpSync);
    RUN_TEST(shouldNotEmitOnFirstWifiObservation);
    RUN_TEST(shouldEmitWifiConnectedAndDisconnectedOnTransitions);
    RUN_TEST(shouldEmitMqttDisconnectedWithErrno);
    RUN_TEST(shouldBuildSensorTransitionEventWithStates);
    RUN_TEST(shouldEscalateSensorTransitionToErrorWhenFailed);
    RUN_TEST(shouldBuildOnlineAvailabilityWithUptimeAndCause);
    RUN_TEST(shouldBuildLwtPayloadOfflineWithoutUptime);
    RUN_TEST(shouldConsumeDistinctSequencesAcrossPayloadTypes);
    RUN_TEST(shouldPublishOnlineAvailabilityRetainedOnConnect);    RUN_TEST(shouldStartInInitializing);
    RUN_TEST(shouldBecomeHealthyOnFirstValidObservation);
    RUN_TEST(shouldStayHealthyBelowErrorThreshold);
    RUN_TEST(shouldDegradeAtErrorThresholdAndKeepLastValidUptime);
    RUN_TEST(shouldRecoverToHealthyOnValidAfterDegraded);
    RUN_TEST(shouldDegradeFromInitializingWhenSensorNeverWorked);
    RUN_TEST(shouldEnterRecoveringOnAdapterRecoveryAttempt);
    RUN_TEST(shouldFailAfterRecoveryBudgetExhausted);
    RUN_TEST(shouldSelfHealFromFailedOnValidObservation);
    RUN_TEST(shouldStayDisabledRegardlessOfObservations);
    RUN_TEST(shouldTreatWarmupDataNotReadyAsNeutral);
    RUN_TEST(shouldTreatPostWarmupDataNotReadyAsError);
    RUN_TEST(shouldTreatValidReadAsValid);
    RUN_TEST(shouldTreatIdleRestartAsRecoveryAttempt);
    RUN_TEST(shouldPublishSensorHealthOnStateChange);
    RUN_TEST(shouldNotRepublishUnchangedStateBeforeSummaryWindow);
    RUN_TEST(shouldPublishSummaryAtSixtySecondsEvenUnchanged);
    RUN_TEST(shouldIncludeCountersAndErrorCodeWhenDegraded);
    RUN_TEST(shouldSuppressDataNotReadyWithinPostRestartWindow);
    RUN_TEST(shouldNotSuppressDataNotReadyAfterPostRestartWindowExpires);
    RUN_TEST(shouldNotSuppressDataNotReadyWithoutAnyRestartAfterBootWarmup);
    RUN_TEST(shouldKeepValidReadingsValidInsidePostRestartWindow);
    RUN_TEST(shouldNotSuppressFailedRestartAsWindow);
    RUN_TEST(shouldMapAllEsp32ResetReasonsToStableNames);
    RUN_TEST(shouldNeverCrashOrReturnEmptyOnUnknownCodes);
    RUN_TEST(shouldClassifyBrownoutAndPowerOnForOperators);
    RUN_TEST(shouldIncrementBootCounterAcrossResetsButResetOnPowerOn);
    RUN_TEST(shouldFormatBootEventSuffixWithCauseAndCount);




    RUN_TEST(shouldAcceptReadingWhenTemperatureAndHumidityAreValid);
    RUN_TEST(shouldAcceptReadingWhenOnlyTemperatureIsValid);
    RUN_TEST(shouldAcceptReadingWhenOnlyHumidityIsValid);
    RUN_TEST(shouldRejectReadingWhenAllSensorValuesAreInvalid);
    RUN_TEST(shouldRejectReadingWhenTemperatureIsBelowMinimum);
    RUN_TEST(shouldRejectReadingWhenTemperatureIsAboveMaximum);
    RUN_TEST(shouldRejectReadingWhenHumidityIsBelowMinimum);
    RUN_TEST(shouldRejectReadingWhenHumidityIsAboveMaximum);
    RUN_TEST(shouldAcceptReadingWhenLuminosityIsValid);
    RUN_TEST(shouldRejectReadingWhenLuminosityIsInvalid);
    RUN_TEST(shouldAcceptReadingWhenPresenceIsValid);
    RUN_TEST(shouldAcceptReadingWhenPresenceIsFalse);
    RUN_TEST(shouldBuildOfficialMqttTopicWhenRoomAndDeviceAreProvided);
    RUN_TEST(shouldNotUseDeprecatedMqttTopicFormat);
    RUN_TEST(shouldBuildPayloadWhenTemperatureAndHumidityAreValid);
    RUN_TEST(shouldBuildPayloadWithLuminosityWhenLightReadingIsValid);
    RUN_TEST(shouldOmitLuminosityWhenLightReadingIsInvalid);
    RUN_TEST(shouldBuildPayloadWithPresenceTrueWhenPresenceDetectedIsNotNull);
    RUN_TEST(shouldBuildPayloadWithPresenceFalseWhenPresenceDetectedIsNotNull);
    RUN_TEST(shouldOmitPresenceWhenPresenceIsAbsent);
    RUN_TEST(shouldOmitTemperatureWhenTemperatureIsInvalid);
    RUN_TEST(shouldOmitHumidityWhenHumidityIsInvalid);
    RUN_TEST(shouldNotBuildPayloadWhenNoSensorValueIsValid);
    RUN_TEST(shouldRejectPublishWhenMeasuredAtIsEmpty);
    RUN_TEST(shouldIncludeMeasuredAtWhenTimestampIsAvailable);
    RUN_TEST(shouldPublishWhenReadingAndTimestampAreValid);
    RUN_TEST(shouldNotPublishWhenReadingIsInvalid);
    RUN_TEST(shouldNotPublishWhenTimestampIsEmpty);
    RUN_TEST(shouldBuildPayloadWithIpAddressWhenValidIpIsProvided);
    RUN_TEST(shouldOmitIpAddressWhenEmptyIpIsProvided);
    RUN_TEST(shouldPublishToOfficialEnvironmentTopic);
    RUN_TEST(shouldBuildAudioCommandAndStatusTopics);
    RUN_TEST(shouldSubscribeAudioCommandTopicAfterMqttConnect);
    RUN_TEST(shouldParseValidPlayAudioUrlCommand);
    RUN_TEST(shouldParsePlayAudioUrlRequestIdAlias);
    RUN_TEST(shouldRejectUnsupportedPlayAudioUrlFormat);
    RUN_TEST(shouldRejectAudioCommandWithoutCommandId);
    RUN_TEST(shouldRejectUnknownAudioCommandType);
    RUN_TEST(shouldRejectAudioVolumeBelowMinimum);
    RUN_TEST(shouldRejectAudioVolumeAboveMaximum);
    RUN_TEST(shouldRejectInvalidAudioJson);
    RUN_TEST(shouldRejectInvalidToneFrequency);
    RUN_TEST(shouldRejectInvalidToneDuration);
    RUN_TEST(shouldRejectHttpsAudioUrl);
    RUN_TEST(shouldAcceptLocalAudioStreamCommand);
    RUN_TEST(shouldRejectStreamWithoutExpiresAt);
    RUN_TEST(shouldRejectPublicAudioUrl);
    RUN_TEST(shouldRejectUrlWithoutHost);
    RUN_TEST(shouldRejectExpiredAudioCommand);
    RUN_TEST(shouldAcceptSupportedWavPcmHeader);
    RUN_TEST(shouldRejectUnsupportedStereoWavHeader);
    RUN_TEST(shouldAcceptStopAudioCommand);
    RUN_TEST(shouldAcceptSetVolumeCommand);
    RUN_TEST(shouldAcceptPlayToneCommand);
    RUN_TEST(shouldEnqueueAudioCommand);
    RUN_TEST(shouldRejectFullAudioQueue);
    RUN_TEST(shouldRespectHighPriorityAudioCommand);
    RUN_TEST(shouldClearAudioQueueOnInterruptFlow);
    RUN_TEST(shouldPreserveFifoForSamePriorityAudioCommands);
    RUN_TEST(shouldNotLoseQueueStateAfterRejectedAudioCommand);
    RUN_TEST(shouldPublishAcceptedAudioStatus);
    RUN_TEST(shouldPublishPlayingAudioStatus);
    RUN_TEST(shouldPublishCompletedAudioStatus);
    RUN_TEST(shouldPublishStoppedAudioStatus);
    RUN_TEST(shouldPublishRejectedAudioStatus);
    RUN_TEST(shouldPublishFailedAudioStatus);
    RUN_TEST(shouldKeepI2sDriverQuietUntilPlaybackCommand);
    RUN_TEST(shouldRunAudioPlaybackFlowWithoutHardware);
    RUN_TEST(shouldStartAudioUrlPlaybackThroughDriver);
    RUN_TEST(shouldAllowSecondAudioUrlAfterFirstCompletesBetweenLoops);
    RUN_TEST(shouldRejectAudioPlaybackWhenDriverCannotStart);
    RUN_TEST(shouldBeCollisionFreeAndSafe);
    RUN_TEST(shouldClassifyLineAsFloatingWhenLevelFollowsInternalPull);
    RUN_TEST(shouldClassifyLineAsDrivenLowWhenSensorHoldsLowAgainstPullUp);
    RUN_TEST(shouldClassifyLineAsDrivenHighWhenSensorHoldsHighAgainstPullDown);
    RUN_TEST(shouldClassifyLineAsInconsistentWhenLevelOpposesBothPulls);
    RUN_TEST(shouldNotReportPresenceFromFloatingLine);
    RUN_TEST(shouldNotReportPresenceFromInconsistentLine);
    RUN_TEST(shouldReportNoPresenceFromDrivenLowLine);
    RUN_TEST(shouldReportPresenceFromDrivenHighLine);
    RUN_TEST(shouldNameDigitalLineStatesForSerialLogs);
    RUN_TEST(shouldComputeSoundStatsFromSamples);
    RUN_TEST(shouldRejectSoundStatsWithoutSamples);
    RUN_TEST(shouldNotOverflowSoundAverageAtFullScale);
    RUN_TEST(shouldMatchDocumentedHardwareMap);
    RUN_TEST(shouldNotDeclarePresenceSensorWithoutInstalledHardware);
    RUN_TEST(shouldNotSampleSoundSensorWithoutInstalledHardware);
    RUN_TEST(shouldOnlyProbeDigitalMotionLinesOnPinsWithInternalPulls);
    RUN_TEST(shouldComputeSensirionCrcReferenceVector);
    RUN_TEST(shouldDecodeValidScd4xMeasurement);
    RUN_TEST(shouldRejectScd4xMeasurementWithBadCrc);
    RUN_TEST(shouldRejectScd4xMeasurementWithZeroCo2);
    RUN_TEST(shouldReadScd4xDataReadyFromLowElevenBits);
    RUN_TEST(shouldShareI2cBusBetweenBh1750AndScd40);
    RUN_TEST(shouldDecodeScd4xSerialNumberFromThreeWords);
    RUN_TEST(shouldRejectScd4xSerialNumberWithBadCrc);
    RUN_TEST(shouldProbeScd4xIdleOnlyAfterRepeatedNotReady);
    RUN_TEST(shouldIncludeCo2PpmAsIntegerWhenReadingHasCo2);
    RUN_TEST(shouldOmitCo2PpmWhenReadingHasNoCo2);
    RUN_TEST(shouldTreatCo2AsValidSensorValue);
    RUN_TEST(shouldApplyOnlyValidScd4xMeasurementToReading);
    RUN_TEST(shouldRejectCo2AboveBackendContractRange);
    RUN_TEST(shouldConnectAnonymouslyWhenNoMqttCredentialsAreConfigured);
    RUN_TEST(shouldConnectWithConfiguredMqttCredentials);
    RUN_TEST(shouldTreatIncompleteMqttCredentialsAsAnonymous);
    RUN_TEST(shouldRecognizeOnlyCompleteMqttCredentials);
    RUN_TEST(shouldKeepLedOffInOffMode);
    RUN_TEST(shouldKeepLedOnInOnMode);
    RUN_TEST(shouldBlinkSlowlyWithHalfDutyCycle);
    RUN_TEST(shouldBlinkIntermittentlyFasterThanSlowBlink);
    RUN_TEST(shouldPulseSoftlyWithShortOffDips);
    RUN_TEST(shouldTurnGreenOffOnCriticalFault);
    RUN_TEST(shouldBlinkGreenSlowlyWhileBooting);
    RUN_TEST(shouldBlinkGreenIntermittentlyWhenMqttUnavailable);
    RUN_TEST(shouldKeepGreenOnWhenOperational);
    RUN_TEST(shouldPulseGreenSoftlyDuringAudioPlayback);
    RUN_TEST(shouldPrioritizeBootOverAudioPlayback);
    RUN_TEST(shouldBlinkRedSlowlyOnSensorFault);
    RUN_TEST(shouldBlinkRedIntermittentlyOnProlongedConnectivityFault);
    RUN_TEST(shouldPrioritizeCriticalFaultOverOtherRedStates);
    RUN_TEST(shouldKeepRedOffInNormalOperation);
    RUN_TEST(shouldShowBootScreenWhileBooting);
    RUN_TEST(shouldStartRotationOnFaceScreen);
    RUN_TEST(shouldRotateFromFaceToEnvironmentAfterDwell);
    RUN_TEST(shouldRotateThroughAllScreensInOrder);
    RUN_TEST(shouldGiveAlertPriorityOverRotation);
    RUN_TEST(shouldShowOfflineScreenWhenWifiDrops);
    RUN_TEST(shouldPreferAlertOverOffline);
    RUN_TEST(shouldResumeRotationWithoutInstantFlipAfterOverride);
    RUN_TEST(shouldResolveAvailableExpressionWhenOperational);
    RUN_TEST(shouldResolveDisconnectedExpressionWhenMqttDown);
    RUN_TEST(shouldResolvePlayingAudioExpression);
    RUN_TEST(shouldResolveAttentionExpressionFromRealMotion);
    RUN_TEST(shouldResolveFaultExpression);
    RUN_TEST(shouldBlinkNaturally);
    RUN_TEST(shouldAnimateMouthOnlyWhilePlayingAudio);
    RUN_TEST(shouldNeverBlinkDuringAttention);
    RUN_TEST(shouldFormatRealMeasurements);
    RUN_TEST(shouldShowUnavailableMarkerWhenReadingsMissing);
    RUN_TEST(shouldShowRadarIdleWhenNoMotion);
    RUN_TEST(shouldMapDiagnosticStatesToShortLabels);
    RUN_TEST(shouldBuildDiagnosticsLines);
    RUN_TEST(shouldNotAlertWhileBooting);
    RUN_TEST(shouldAlertOnWifiLoss);
    RUN_TEST(shouldAlertOnMqttLossOnlyWhenWifiUp);
    RUN_TEST(shouldAlertOnSensorFailures);
    RUN_TEST(shouldNotAlertWhenEverythingHealthy);
    RUN_TEST(shouldCapAlertListAtMaximum);
    RUN_TEST(shouldStayInertWhenOledAbsent);
    RUN_TEST(shouldReportZeroAddressWhenOledAbsent);
    RUN_TEST(shouldStayInertWhenLedPinsUnavailable);
    RUN_TEST(shouldAlertWhenCo2ExceedsThreshold);
    RUN_TEST(shouldNotAlertWhenCo2AtThreshold);
    RUN_TEST(shouldAlertWhenTemperatureExceedsThreshold);
    RUN_TEST(shouldNotInventEnvironmentalDataWhenReadingsMissing);
    RUN_TEST(shouldResolveRestingExpressionAfterExtendedInactivity);
    RUN_TEST(shouldPreferAttentionOverResting);
    RUN_TEST(shouldKeepRestingEyesClosed);
    RUN_TEST(shouldHaveSdMelodyShapes);
    RUN_TEST(shouldFireOnBootCompletionEdge);
    RUN_TEST(shouldFireAlertEnvOnlyOnEdge);
    RUN_TEST(shouldNotFireBeforeBootCompletes);
    RUN_TEST(shouldRespectAlertEnvCooldownOnOscillation);
    RUN_TEST(shouldFireConnectivityLostAndRecovered);
    RUN_TEST(shouldPickHighestPriorityWhenMultipleEdges);
    RUN_TEST(shouldComputeQuietWindowCorrectly);
    RUN_TEST(shouldHandleWraparoundWindow);
    RUN_TEST(shouldBlockEverythingInsideQuietWindow);
    RUN_TEST(shouldAllowEverythingOutsideQuietWhenTimeKnown);
    RUN_TEST(shouldSuppressLowPriorityWhenTimeUnknown);
    RUN_TEST(shouldHaveCooldownsPerSdd);
    RUN_TEST(shouldBuildAnonymousMqttProbeWithoutCredentials);
    RUN_TEST(shouldAcceptValidMqttProbeConnackAndRejectNonMqttBytes);
    RUN_TEST(shouldValidatePrivateSlash24SubnetsAndRejectPublicOrWideMasks);
    RUN_TEST(shouldScanSlash24InBatchesSkipSelfIpAndResolveSingleBroker);
    RUN_TEST(shouldFailClosedWithoutConnectingWhenMultipleBrokersRespondOnSubnet);
    RUN_TEST(shouldFallbackFromStaleConfiguredIpToSubnetScanAndPersistNewHost);
    RUN_TEST(shouldConnectDirectlyViaCachedNvsHostBeforeScanningWhenConfiguredIpIsStale);
    RUN_TEST(shouldSupportAutoTokenWithoutTryingLiteralConfiguredHost);
    RUN_TEST(shouldNotPersistDiscoveredHostWhenAuthenticatedConnectFails);
    RUN_TEST(shouldRespectRetryCooldownAndDisableScanWhenAutoDiscoveryFlagIsFalse);
    RUN_TEST(shouldParseValidSemver);
    RUN_TEST(shouldRejectMalformedVersions);
    RUN_TEST(shouldOrderVersionsCorrectly);
    RUN_TEST(shouldAcceptValidManifest);
    RUN_TEST(shouldRejectTargetMismatch);
    RUN_TEST(shouldRejectSameOrOlderVersion);
    RUN_TEST(shouldRejectMalformedSha256);
    RUN_TEST(shouldRejectNonHttpScheme);
    RUN_TEST(shouldRejectHttpUrlWhenHttpsIsRequired);
    RUN_TEST(shouldRejectMissingOrMalformedOtaSignature);
    RUN_TEST(shouldRejectMissingOrMismatchedOtaKeyId);
    RUN_TEST(shouldRejectOversizedImage);
    RUN_TEST(shouldParseValidTriggerPayload);
    RUN_TEST(shouldParseKeyIdAndSignatureFromTriggerPayload);
    RUN_TEST(shouldBuildCanonicalOtaMessageWithLowercaseSha256);
    RUN_TEST(shouldDecodeValidHexAndRejectOddOrNonHexSignature);
    RUN_TEST(shouldRejectInvalidJsonPayload);
    RUN_TEST(shouldRejectOversizedPayload);
    RUN_TEST(shouldWalkHappyPathStates);
    RUN_TEST(shouldCooldownAfterFailureBeforeAcceptingAgain);
    RUN_TEST(shouldRejectIllegalTransitions);
    RUN_TEST(shouldAcceptValidTriggerAndStartDownload);
    RUN_TEST(shouldRejectTriggerWhenSignatureVerifierIsMissing);
    RUN_TEST(shouldRejectTriggerWhenSignatureVerificationFailsWithoutStartingDownload);
    RUN_TEST(shouldRejectTriggerWithStableReason);
    RUN_TEST(shouldRejectTriggerWhileBusy);
    RUN_TEST(shouldSignalRebootWhenDownloadCompletes);
    RUN_TEST(shouldCooldownOnFailureAndRecoverAfterTimeout);
    RUN_TEST(shouldCooldownWhenUpdaterBeginFails);
    RUN_TEST(shouldDecideBootConfirmCorrectly);
    RUN_TEST(shouldStartEmptyWithoutAnyMotion);
    RUN_TEST(shouldOccupyImmediatelyOnFirstMotion);
    RUN_TEST(shouldStayOccupiedBeforeClearWindowEnds);
    RUN_TEST(shouldReleaseAfterFullWindowWithoutMotion);
    RUN_TEST(shouldRestartClearWindowOnAnyMotion);
    RUN_TEST(shouldCountWindowFromLastHighSample);
    RUN_TEST(shouldCountRisingEdgesNotHighSamples);
    RUN_TEST(shouldTreatInvalidSampleAsNoMotion);
    RUN_TEST(shouldReleaseAcrossMillisWraparound);
    RUN_TEST(shouldPublishPresenceOnFirstLoop);
    RUN_TEST(shouldPublishImmediatelyOnOccupancyTransition);
    RUN_TEST(shouldNotRepublishUnchangedPresenceBeforeSummary);
    RUN_TEST(shouldRetryTransitionAfterReconnect);
    RUN_TEST(shouldPreferUsableSignalOverHigherPriority);
    RUN_TEST(shouldUseTheTlsPortWhenTlsIsEnabled);
    RUN_TEST(shouldKeepThePlaintextPortOnlyWhenTlsIsDisabled);
    RUN_TEST(shouldNotSendAPlaintextMqttProbeToTheTlsListener);
    RUN_TEST(shouldDefaultToTheStandardMqttTlsPort);
    RUN_TEST(shouldKeepOwnerPriorityAmongUsableNetworks);
    RUN_TEST(shouldKeepPriorityAmongWeakNetworks);
    RUN_TEST(shouldBreakPriorityTieByRssi);
    RUN_TEST(shouldNotRoamOnGoodSignal);
    RUN_TEST(shouldRoamAfterSustainedWeakSignal);
    RUN_TEST(shouldIgnoreBriefDipsInSignal);
    RUN_TEST(shouldNotRoamWhileBusy);
    RUN_TEST(shouldRespectRoamCooldown);
    RUN_TEST(shouldResetWeakTimerWhenDisconnected);
    RUN_TEST(shouldPublishLinkOnFirstLoopWithSignalFields);
    RUN_TEST(shouldPublishLinkOnlyEverySummaryPeriod);
    RUN_TEST(shouldPublishLinkRightAfterReconnect);
    RUN_TEST(shouldCountRoamAttempts);
    RUN_TEST(shouldParseValidDisplayCommand);
    RUN_TEST(shouldDefaultDisplayDurationAndAcceptClear);
    RUN_TEST(shouldRejectInvalidDisplayCommands);
    RUN_TEST(shouldExpireHouseMoodOnItsOwn);
    RUN_TEST(shouldClearHouseMoodOnCommand);
    RUN_TEST(shouldExpireHouseMoodAcrossMillisWraparound);
    RUN_TEST(shouldShowHouseAlertEvenWhileSpeaking);
    RUN_TEST(shouldKeepFaultsAndDisconnectionAboveHouseMood);
    RUN_TEST(shouldHoldFaceScreenWhileHouseMoodActive);
    RUN_TEST(shouldDrawAlertFaceWithoutBlinking);
    return UNITY_END();
}
