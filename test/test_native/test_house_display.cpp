#include <unity.h>

#include <ArduinoJson.h>

#include <string>

#include "DisplayStateMachine.h"
#include "FaceAnimation.h"
#include "IMqttClient.h"
#include "connectivity/LinkReporter.h"
#include "connectivity/WifiSignalPolicy.h"
#include "display/DisplayCommandParser.h"
#include "display/HouseMood.h"
#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"

// Firmware 0.1.6: LinkV1 (sinal Wi-Fi para o Home Assistant) e DisplayCommandV1
// (humor da casa no rosto do Nelson).

namespace {

class LinkSpyMqtt final : public IMqttClient {
public:
    bool connectedValue = true;
    int publishCalls = 0;
    std::string lastTopic;
    std::string lastPayload;

    bool connected() override { return connectedValue; }
    bool connect(const char*, const char*, const char*) override { return true; }
    bool publish(const char* topic, const char* payload) override {
        ++publishCalls;
        lastTopic = topic;
        lastPayload = payload;
        return true;
    }
    bool subscribe(const char*) override { return true; }
    void setCallback(MqttMessageCallback) override {}
    void loop() override {}
    int state() override { return 0; }
};

}  // namespace

// ---------- LinkV1 ----------

void shouldPublishLinkOnFirstLoopWithSignalFields() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0x1234u, 0x5678u);
    LinkSpyMqtt client;
    connectivity::WeakSignalRoamer roamer;
    roamer.observe(true, -61, 1000, true);
    connectivity::LinkReporter reporter(device, firmware, boot);
    connectivity::LinkSnapshot snap;
    snap.rssiDbm = -61;
    snap.roamer = &roamer;

    TEST_ASSERT_TRUE(reporter.loop(2000, client, snap, true));
    TEST_ASSERT_EQUAL_STRING("home/bedroom/esp32-bedroom-01/link", client.lastTopic.c_str());
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, client.lastPayload.c_str()));
    TEST_ASSERT_EQUAL_INT(-61, doc["rssiDbm"].as<int>());
    TEST_ASSERT_EQUAL_INT(-61, doc["rssiAvgDbm"].as<int>());
    TEST_ASSERT_TRUE(doc["usable"].as<bool>());
    TEST_ASSERT_FALSE(doc["weak"].as<bool>());
    TEST_ASSERT_EQUAL_UINT32(0, doc["roamAttempts"].as<uint32_t>());
    TEST_ASSERT_TRUE(doc["ssid"].isNull());
}

void shouldPublishLinkOnlyEverySummaryPeriod() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0x1234u, 0x5678u);
    LinkSpyMqtt client;
    connectivity::LinkReporter reporter(device, firmware, boot);
    connectivity::LinkSnapshot snap;
    snap.rssiDbm = -70;

    TEST_ASSERT_TRUE(reporter.loop(1000, client, snap, true));
    TEST_ASSERT_FALSE(reporter.loop(1000 + connectivity::kLinkSummaryPeriodMs - 1, client, snap, true));
    TEST_ASSERT_TRUE(reporter.loop(1000 + connectivity::kLinkSummaryPeriodMs, client, snap, true));
    TEST_ASSERT_EQUAL_INT(2, client.publishCalls);
}

void shouldPublishLinkRightAfterReconnect() {
    DeviceIdentity device("esp32-bedroom-01", "bedroom");
    FirmwareIdentity firmware;
    BootIdentity boot(0x1234u, 0x5678u);
    LinkSpyMqtt client;
    connectivity::LinkReporter reporter(device, firmware, boot);
    connectivity::LinkSnapshot snap;
    snap.rssiDbm = -82;

    TEST_ASSERT_TRUE(reporter.loop(1000, client, snap, true));
    client.connectedValue = false;
    TEST_ASSERT_FALSE(reporter.loop(5000, client, snap, true));
    client.connectedValue = true;
    TEST_ASSERT_TRUE(reporter.loop(6000, client, snap, true));
    JsonDocument doc;
    deserializeJson(doc, client.lastPayload.c_str());
    TEST_ASSERT_FALSE(doc["usable"].as<bool>());
}

void shouldCountRoamAttempts() {
    connectivity::WeakSignalRoamer roamer;
    TEST_ASSERT_EQUAL_UINT32(0, roamer.roamAttempts());
    roamer.noteRoamAttempt(1000);
    roamer.noteRoamAttempt(700000);
    TEST_ASSERT_EQUAL_UINT32(2, roamer.roamAttempts());
}

// ---------- DisplayCommandV1 parser ----------

void shouldParseValidDisplayCommand() {
    DisplayCommandParseResult r = parseDisplayCommand(
        "{\"commandId\":\"porta-1\",\"mood\":\"alert\",\"label\":\"PORTA ABERTA\",\"durationSeconds\":600}");
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL(HouseMood::Alert, r.command.mood);
    TEST_ASSERT_EQUAL_STRING("PORTA ABERTA", r.command.label.c_str());
    TEST_ASSERT_EQUAL_UINT32(600000, r.command.durationMs);
    TEST_ASSERT_EQUAL_STRING("porta-1", r.command.commandId.c_str());
}

void shouldDefaultDisplayDurationAndAcceptClear() {
    DisplayCommandParseResult r = parseDisplayCommand("{\"mood\":\"happy\"}");
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_UINT32(kHouseMoodDefaultDurationMs, r.command.durationMs);
    DisplayCommandParseResult c = parseDisplayCommand("{\"mood\":\"clear\"}");
    TEST_ASSERT_TRUE(c.ok);
    TEST_ASSERT_EQUAL(HouseMood::None, c.command.mood);
}

void shouldRejectInvalidDisplayCommands() {
    TEST_ASSERT_EQUAL_STRING("invalid_json", parseDisplayCommand("{mood").reason);
    TEST_ASSERT_EQUAL_STRING("not_an_object", parseDisplayCommand("[1]").reason);
    TEST_ASSERT_EQUAL_STRING("mood_invalid", parseDisplayCommand("{\"mood\":\"thinking\"}").reason);
    TEST_ASSERT_EQUAL_STRING("mood_invalid", parseDisplayCommand("{\"label\":\"X\"}").reason);
    TEST_ASSERT_EQUAL_STRING("label_invalid",
                             parseDisplayCommand("{\"mood\":\"alert\",\"label\":\"ESTE TEXTO E LONGO DEMAIS\"}").reason);
    TEST_ASSERT_EQUAL_STRING("label_invalid",
                             parseDisplayCommand("{\"mood\":\"alert\",\"label\":\"JAN\\u00c9LA\"}").reason);
    TEST_ASSERT_EQUAL_STRING("duration_out_of_range",
                             parseDisplayCommand("{\"mood\":\"alert\",\"durationSeconds\":1}").reason);
    TEST_ASSERT_EQUAL_STRING("duration_out_of_range",
                             parseDisplayCommand("{\"mood\":\"alert\",\"durationSeconds\":99999}").reason);
    TEST_ASSERT_EQUAL_STRING("duration_invalid",
                             parseDisplayCommand("{\"mood\":\"alert\",\"durationSeconds\":\"60\"}").reason);
    TEST_ASSERT_EQUAL_STRING("payload_size", parseDisplayCommand("").reason);
}

// ---------- HouseMoodState ----------

void shouldExpireHouseMoodOnItsOwn() {
    HouseMoodState state;
    state.apply(HouseMood::Concerned, "ABRA A JANELA", 60000, 1000);
    TEST_ASSERT_EQUAL(HouseMood::Concerned, state.current(60999));
    TEST_ASSERT_EQUAL_STRING("ABRA A JANELA", state.label());
    TEST_ASSERT_EQUAL(HouseMood::None, state.current(61000));
    TEST_ASSERT_EQUAL_STRING("", state.label());
}

void shouldClearHouseMoodOnCommand() {
    HouseMoodState state;
    state.apply(HouseMood::Alert, "PORTA ABERTA", 600000, 1000);
    state.apply(HouseMood::None, "", 0, 2000);
    TEST_ASSERT_EQUAL(HouseMood::None, state.current(2001));
}

void shouldExpireHouseMoodAcrossMillisWraparound() {
    HouseMoodState state;
    const uint32_t start = 0xFFFFFFFFu - 1000;
    state.apply(HouseMood::Happy, "BEM-VINDO", 5000, start);
    TEST_ASSERT_EQUAL(HouseMood::Happy, state.current(start + 3000));  // wrapped
    TEST_ASSERT_EQUAL(HouseMood::None, state.current(start + 5000));
}

// ---------- face + screen ----------

void shouldShowHouseAlertEvenWhileSpeaking() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.audioPlaying = true;
    in.houseMood = HouseMood::Alert;
    TEST_ASSERT_EQUAL(FaceExpression::HouseAlert, resolveFaceExpression(in));
    in.houseMood = HouseMood::Concerned;
    TEST_ASSERT_EQUAL(FaceExpression::PlayingAudio, resolveFaceExpression(in));
    in.audioPlaying = false;
    TEST_ASSERT_EQUAL(FaceExpression::HouseConcerned, resolveFaceExpression(in));
    in.houseMood = HouseMood::Happy;
    in.motionRecentlyDetected = true;
    TEST_ASSERT_EQUAL(FaceExpression::HouseHappy, resolveFaceExpression(in));
}

void shouldKeepFaultsAndDisconnectionAboveHouseMood() {
    FaceExpressionInputs in;
    in.wifiConnected = true;
    in.mqttConnected = true;
    in.houseMood = HouseMood::Alert;
    in.faultActive = true;
    TEST_ASSERT_EQUAL(FaceExpression::Fault, resolveFaceExpression(in));
    in.mqttConnected = false;
    TEST_ASSERT_EQUAL(FaceExpression::Disconnected, resolveFaceExpression(in));
}

void shouldHoldFaceScreenWhileHouseMoodActive() {
    DisplayTimingConfig cfg;
    DisplayRotation rot;
    DisplayInputs in;
    in.wifiConnected = true;
    in.houseMoodActive = true;
    for (unsigned long t = 0; t < 120000; t += 1000) {
        TEST_ASSERT_EQUAL(DisplayScreen::Face, resolveDisplayScreen(in, cfg, rot, t));
    }
    in.hasAlert = true;  // sensor alerts still win
    TEST_ASSERT_EQUAL(DisplayScreen::Alert, resolveDisplayScreen(in, cfg, rot, 121000));
}

void shouldDrawAlertFaceWithoutBlinking() {
    for (unsigned long t = 0; t < 10000; t += 50) {
        const FaceFrame f = computeFaceFrame(FaceExpression::HouseAlert, t);
        TEST_ASSERT_TRUE(f.eyesOpen);
        TEST_ASSERT_FALSE(f.mouthSmile);
        TEST_ASSERT_EQUAL_INT(5, f.eyeRadius);
    }
    TEST_ASSERT_TRUE(computeFaceFrame(FaceExpression::HouseHappy, 1000).mouthSmile);
    TEST_ASSERT_FALSE(computeFaceFrame(FaceExpression::HouseConcerned, 1000).mouthSmile);
}
