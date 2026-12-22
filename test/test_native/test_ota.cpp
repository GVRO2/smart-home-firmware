#include <unity.h>

#include <string>

#include "ota/IOtaUpdater.h"
#include "ota/OtaManifest.h"
#include "ota/OtaStateMachine.h"
#include "ota/OtaTriggerParser.h"
#include "ota/OtaUpdateService.h"
#include "ota/OtaVersion.h"

// NDC-12/13 - nucleo OTA: versao, validacao de artefato, maquina de estados,
// parsing de trigger e orquestracao com confirmacao de boot.

namespace {

const char* kValidSha = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
const uint32_t kMaxImage = 1900U * 1024U;

OtaManifest validManifest() {
    OtaManifest manifest;
    manifest.url = "http://192.168.1.4:8080/firmware/0.2.0.bin";
    manifest.version = "0.2.0";
    manifest.sha256 = kValidSha;
    manifest.target = "esp32dev";
    manifest.sizeBytes = 1100U * 1024U;
    return manifest;
}

std::string validTriggerJson() {
    return std::string("{\"url\":\"http://192.168.1.4:8080/firmware/0.2.0.bin\",") +
           "\"version\":\"0.2.0\",\"sha256\":\"" + kValidSha + "\"," +
           "\"target\":\"esp32dev\",\"sizeBytes\":1126400}";
}

OtaUpdateService makeService() {
    OtaUpdateService::Config config;
    config.deviceTarget = "esp32dev";
    config.currentVersion = "0.1.0";
    config.maxImageBytes = kMaxImage;
    config.cooldownMs = 60000;
    config.confirmTimeoutMs = 120000;
    return OtaUpdateService(config);
}

class SpyOtaUpdater final : public IOtaUpdater {
public:
    int beginCalls = 0;
    int abortCalls = 0;
    bool beginResult = true;
    StepResult nextStep = StepResult::IN_PROGRESS;
    OtaManifest lastManifest;

    bool begin(const OtaManifest& manifest) override {
        ++beginCalls;
        lastManifest = manifest;
        return beginResult;
    }
    StepResult step() override { return nextStep; }
    void abort() override { ++abortCalls; }
};

}  // namespace

void shouldParseValidSemver() {
    OtaVersion version = OtaVersion::parse("1.2.3");
    TEST_ASSERT_TRUE(version.valid);
    TEST_ASSERT_EQUAL_UINT32(1, version.major);
    TEST_ASSERT_EQUAL_UINT32(2, version.minor);
    TEST_ASSERT_EQUAL_UINT32(3, version.patch);
}

void shouldRejectMalformedVersions() {
    TEST_ASSERT_FALSE(OtaVersion::parse("").valid);
    TEST_ASSERT_FALSE(OtaVersion::parse("1.2").valid);
    TEST_ASSERT_FALSE(OtaVersion::parse("1.2.3.4").valid);
    TEST_ASSERT_FALSE(OtaVersion::parse("1.2.x").valid);
    TEST_ASSERT_FALSE(OtaVersion::parse("1..3").valid);
}

void shouldOrderVersionsCorrectly() {
    TEST_ASSERT_EQUAL(-1, OtaVersion::parse("0.1.0").compareTo(OtaVersion::parse("0.2.0")));
    TEST_ASSERT_EQUAL(1, OtaVersion::parse("1.0.0").compareTo(OtaVersion::parse("0.9.9")));
    TEST_ASSERT_EQUAL(0, OtaVersion::parse("0.1.0").compareTo(OtaVersion::parse("0.1.0")));
    TEST_ASSERT_EQUAL(-1, OtaVersion::parse("0.1.9").compareTo(OtaVersion::parse("0.1.10")));
}

void shouldAcceptValidManifest() {
    OtaValidationResult result = OtaManifestValidator().validate(
        validManifest(), "esp32dev", "0.1.0", kMaxImage);
    TEST_ASSERT_TRUE(result.accepted);
}

void shouldRejectTargetMismatch() {
    OtaValidationResult result = OtaManifestValidator().validate(
        validManifest(), "esp32s3", "0.1.0", kMaxImage);
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("target_mismatch", result.reason);
}

void shouldRejectSameOrOlderVersion() {
    OtaValidationResult same = OtaManifestValidator().validate(
        validManifest(), "esp32dev", "0.2.0", kMaxImage);
    TEST_ASSERT_FALSE(same.accepted);
    TEST_ASSERT_EQUAL_STRING("version_not_newer", same.reason);
    OtaValidationResult older = OtaManifestValidator().validate(
        validManifest(), "esp32dev", "0.3.0", kMaxImage);
    TEST_ASSERT_FALSE(older.accepted);
}

void shouldRejectMalformedSha256() {
    OtaManifest manifest = validManifest();
    manifest.sha256 = "abc123";
    OtaValidationResult result = OtaManifestValidator().validate(
        manifest, "esp32dev", "0.1.0", kMaxImage);
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("sha256_malformed", result.reason);
}

void shouldRejectNonHttpScheme() {
    OtaManifest manifest = validManifest();
    manifest.url = "ftp://192.168.1.4/fw.bin";
    OtaValidationResult result = OtaManifestValidator().validate(
        manifest, "esp32dev", "0.1.0", kMaxImage);
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("url_scheme_not_allowed", result.reason);
}

void shouldRejectOversizedImage() {
    OtaManifest manifest = validManifest();
    manifest.sizeBytes = kMaxImage + 1;
    OtaValidationResult result = OtaManifestValidator().validate(
        manifest, "esp32dev", "0.1.0", kMaxImage);
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("image_too_large", result.reason);
}

void shouldParseValidTriggerPayload() {
    OtaTriggerParseResult result = OtaTriggerParser().parse(validTriggerJson());
    TEST_ASSERT_TRUE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("0.2.0", result.manifest.version.c_str());
    TEST_ASSERT_EQUAL_UINT32(1126400, result.manifest.sizeBytes);
}

void shouldRejectInvalidJsonPayload() {
    OtaTriggerParseResult result = OtaTriggerParser().parse("{not json");
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("json_invalid", result.reason);
}

void shouldRejectOversizedPayload() {
    OtaTriggerParseResult result = OtaTriggerParser().parse(std::string(2048, 'x'));
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("payload_too_large", result.reason);
}

void shouldWalkHappyPathStates() {
    OtaStateMachine machine;
    TEST_ASSERT_TRUE(machine.canAcceptTrigger());
    TEST_ASSERT_TRUE(machine.begin());
    TEST_ASSERT_EQUAL(OtaState::DOWNLOADING, machine.state());
    TEST_ASSERT_FALSE(machine.canAcceptTrigger());
    TEST_ASSERT_TRUE(machine.completeDownload());
    TEST_ASSERT_EQUAL(OtaState::PENDING_REBOOT, machine.state());
    TEST_ASSERT_TRUE(machine.beginPendingConfirm());
    TEST_ASSERT_TRUE(machine.confirm());
    TEST_ASSERT_EQUAL(OtaState::IDLE, machine.state());
}

void shouldCooldownAfterFailureBeforeAcceptingAgain() {
    OtaStateMachine machine;
    machine.begin();
    TEST_ASSERT_TRUE(machine.fail());
    TEST_ASSERT_EQUAL(OtaState::COOLDOWN, machine.state());
    TEST_ASSERT_FALSE(machine.canAcceptTrigger());
    TEST_ASSERT_TRUE(machine.cooldownElapsed());
    TEST_ASSERT_TRUE(machine.canAcceptTrigger());
}

void shouldRejectIllegalTransitions() {
    OtaStateMachine machine;
    TEST_ASSERT_FALSE(machine.completeDownload());
    TEST_ASSERT_FALSE(machine.confirm());
    TEST_ASSERT_FALSE(machine.fail());
}

void shouldAcceptValidTriggerAndStartDownload() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    service.attachUpdater(&updater);
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(validTriggerJson(), 1000);
    TEST_ASSERT_TRUE(outcome.accepted);
    TEST_ASSERT_EQUAL(1, updater.beginCalls);
    TEST_ASSERT_EQUAL(OtaState::DOWNLOADING, service.state());
}

void shouldRejectTriggerWithStableReason() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    service.attachUpdater(&updater);
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(std::string("{\"url\":\"http://192.168.1.4/fw.bin\",\"version\":\"0.2.0\",") +
        "\"target\":\"esp32dev\",\"sizeBytes\":1126400}", 1000);
    TEST_ASSERT_FALSE(outcome.accepted);
    TEST_ASSERT_EQUAL_STRING("sha256_malformed", outcome.reason);
    TEST_ASSERT_EQUAL(0, updater.beginCalls);
}

void shouldRejectTriggerWhileBusy() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    service.attachUpdater(&updater);
    service.onTriggerPayload(validTriggerJson(), 1000);
    OtaUpdateService::TriggerOutcome second = service.onTriggerPayload(validTriggerJson(), 2000);
    TEST_ASSERT_FALSE(second.accepted);
    TEST_ASSERT_EQUAL_STRING("busy", second.reason);
    TEST_ASSERT_EQUAL(1, updater.beginCalls);
}

void shouldSignalRebootWhenDownloadCompletes() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    service.attachUpdater(&updater);
    service.onTriggerPayload(validTriggerJson(), 1000);
    updater.nextStep = IOtaUpdater::StepResult::COMPLETE_OK;
    TEST_ASSERT_TRUE(service.loop(2000));
    TEST_ASSERT_EQUAL(OtaState::PENDING_REBOOT, service.state());
}

void shouldCooldownOnFailureAndRecoverAfterTimeout() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    service.attachUpdater(&updater);
    service.onTriggerPayload(validTriggerJson(), 1000);
    updater.nextStep = IOtaUpdater::StepResult::FAILED_TRANSIENT;
    TEST_ASSERT_FALSE(service.loop(2000));
    TEST_ASSERT_EQUAL(1, updater.abortCalls);
    TEST_ASSERT_EQUAL(OtaState::COOLDOWN, service.state());
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(validTriggerJson(), 30000);
    TEST_ASSERT_FALSE(outcome.accepted);
    service.loop(2000 + 60001);
    TEST_ASSERT_EQUAL(OtaState::IDLE, service.state());
}

void shouldCooldownWhenUpdaterBeginFails() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    updater.beginResult = false;  // particao quebrada, memoria, etc.
    service.attachUpdater(&updater);
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(validTriggerJson(), 1000);
    TEST_ASSERT_FALSE(outcome.accepted);
    TEST_ASSERT_EQUAL_STRING("updater_begin_failed", outcome.reason);
    TEST_ASSERT_EQUAL(OtaState::COOLDOWN, service.state());
    // Trigger imediato seguinte e rejeitado como busy — sem tempestade.
    OtaUpdateService::TriggerOutcome second = service.onTriggerPayload(validTriggerJson(), 2000);
    TEST_ASSERT_FALSE(second.accepted);
    TEST_ASSERT_EQUAL(1, updater.beginCalls);  // nenhuma tentativa extra
}

void shouldDecideBootConfirmCorrectly() {
    using Decision = OtaUpdateService::BootConfirmDecision;
    TEST_ASSERT_EQUAL(Decision::MARK_VALID,
                      OtaUpdateService::decideBootConfirm(true, 5000, 120000));
    TEST_ASSERT_EQUAL(Decision::KEEP_WAITING,
                      OtaUpdateService::decideBootConfirm(false, 5000, 120000));
    TEST_ASSERT_EQUAL(Decision::GIVE_UP,
                      OtaUpdateService::decideBootConfirm(false, 120000, 120000));
}
