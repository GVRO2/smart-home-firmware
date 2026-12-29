#include <unity.h>

#include <cstdint>
#include <string>

#include "ota/IOtaSignatureVerifier.h"
#include "ota/IOtaUpdater.h"
#include "ota/OtaManifest.h"
#include "ota/OtaSigningCanonical.h"
#include "ota/OtaStateMachine.h"
#include "ota/OtaTriggerParser.h"
#include "ota/OtaUpdateService.h"
#include "ota/OtaVersion.h"

// NDC-12/13 + SEC-12/23 - nucleo OTA: versao, validacao de artefato, HTTPS
// obrigatorio, assinatura ECDSA P-256 fail-closed, maquina de estados,
// parsing de trigger e orquestracao com confirmacao de boot.

namespace {

const char* kValidSha = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
const char* kValidKeyId = "0123456789abcdef";
// 70 bytes DER hex (140 chars) — formato valido para testes de validacao.
const char* kValidSigHex =
    "304402201111111111111111111111111111111111111111111111111111111111111111"
    "02202222222222222222222222222222222222222222222222222222222222222222";
const uint32_t kMaxImage = 1900U * 1024U;

OtaManifest validManifest() {
    OtaManifest manifest;
    manifest.url = "https://192.168.1.4:8443/ota/0.2.0.bin";
    manifest.version = "0.2.0";
    manifest.sha256 = kValidSha;
    manifest.target = "esp32dev";
    manifest.sizeBytes = 1100U * 1024U;
    manifest.keyId = kValidKeyId;
    manifest.signature = kValidSigHex;
    return manifest;
}

OtaValidationPolicy validPolicy() {
    OtaValidationPolicy policy;
    policy.requireHttps = true;
    policy.requireSignature = true;
    policy.expectedKeyId = kValidKeyId;
    return policy;
}

std::string validTriggerJson() {
    return std::string("{\"url\":\"https://192.168.1.4:8443/ota/0.2.0.bin\",") +
           "\"version\":\"0.2.0\",\"sha256\":\"" + kValidSha + "\"," +
           "\"target\":\"esp32dev\",\"sizeBytes\":1126400," +
           "\"keyId\":\"" + kValidKeyId + "\"," +
           "\"signature\":\"" + kValidSigHex + "\"}";
}

OtaUpdateService makeService() {
    OtaUpdateService::Config config;
    config.deviceTarget = "esp32dev";
    config.currentVersion = "0.1.0";
    config.maxImageBytes = kMaxImage;
    config.cooldownMs = 60000;
    config.confirmTimeoutMs = 120000;
    config.expectedKeyId = kValidKeyId;
    config.requireHttps = true;
    config.requireSignature = true;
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

class StubOtaSignatureVerifier final : public IOtaSignatureVerifier {
public:
    int verifyCalls = 0;
    bool result = true;
    std::string lastCanonical;
    std::string lastSignatureHex;

    bool verify(const std::string& canonicalMessage,
                const std::string& signatureHex) override {
        ++verifyCalls;
        lastCanonical = canonicalMessage;
        lastSignatureHex = signatureHex;
        return result;
    }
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
        validManifest(), "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_TRUE(result.accepted);
}

void shouldRejectTargetMismatch() {
    OtaValidationResult result = OtaManifestValidator().validate(
        validManifest(), "esp32s3", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("target_mismatch", result.reason);
}

void shouldRejectSameOrOlderVersion() {
    OtaValidationResult same = OtaManifestValidator().validate(
        validManifest(), "esp32dev", "0.2.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(same.accepted);
    TEST_ASSERT_EQUAL_STRING("version_not_newer", same.reason);
    OtaValidationResult older = OtaManifestValidator().validate(
        validManifest(), "esp32dev", "0.3.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(older.accepted);
}

void shouldRejectMalformedSha256() {
    OtaManifest manifest = validManifest();
    manifest.sha256 = "abc123";
    OtaValidationResult result = OtaManifestValidator().validate(
        manifest, "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("sha256_malformed", result.reason);
}

void shouldRejectNonHttpScheme() {
    OtaManifest manifest = validManifest();
    manifest.url = "ftp://192.168.1.4/fw.bin";
    OtaValidationResult result = OtaManifestValidator().validate(
        manifest, "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("url_scheme_not_allowed", result.reason);
}

void shouldRejectHttpUrlWhenHttpsIsRequired() {
    OtaManifest manifest = validManifest();
    manifest.url = "http://192.168.1.4:8080/fw.bin";
    OtaValidationResult result = OtaManifestValidator().validate(
        manifest, "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("url_scheme_not_allowed", result.reason);
}

void shouldRejectMissingOrMalformedOtaSignature() {
    OtaManifest missing = validManifest();
    missing.signature = "";
    OtaValidationResult r1 = OtaManifestValidator().validate(
        missing, "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(r1.accepted);
    TEST_ASSERT_EQUAL_STRING("signature_missing", r1.reason);

    OtaManifest malformed = validManifest();
    malformed.signature = "3044abcd";
    OtaValidationResult r2 = OtaManifestValidator().validate(
        malformed, "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(r2.accepted);
    TEST_ASSERT_EQUAL_STRING("signature_malformed", r2.reason);
}

void shouldRejectMissingOrMismatchedOtaKeyId() {
    OtaManifest missing = validManifest();
    missing.keyId = "";
    OtaValidationResult r1 = OtaManifestValidator().validate(
        missing, "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(r1.accepted);
    TEST_ASSERT_EQUAL_STRING("key_id_missing", r1.reason);

    OtaManifest mismatched = validManifest();
    mismatched.keyId = "fedcba9876543210";
    OtaValidationResult r2 = OtaManifestValidator().validate(
        mismatched, "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(r2.accepted);
    TEST_ASSERT_EQUAL_STRING("key_id_mismatch", r2.reason);
}

void shouldRejectOversizedImage() {
    OtaManifest manifest = validManifest();
    manifest.sizeBytes = kMaxImage + 1;
    OtaValidationResult result = OtaManifestValidator().validate(
        manifest, "esp32dev", "0.1.0", kMaxImage, validPolicy());
    TEST_ASSERT_FALSE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("image_too_large", result.reason);
}

void shouldParseValidTriggerPayload() {
    OtaTriggerParseResult result = OtaTriggerParser().parse(validTriggerJson());
    TEST_ASSERT_TRUE(result.accepted);
    TEST_ASSERT_EQUAL_STRING("0.2.0", result.manifest.version.c_str());
    TEST_ASSERT_EQUAL_UINT32(1126400, result.manifest.sizeBytes);
}

void shouldParseKeyIdAndSignatureFromTriggerPayload() {
    OtaTriggerParseResult result = OtaTriggerParser().parse(validTriggerJson());
    TEST_ASSERT_TRUE(result.accepted);
    TEST_ASSERT_EQUAL_STRING(kValidKeyId, result.manifest.keyId.c_str());
    TEST_ASSERT_EQUAL_STRING(kValidSigHex, result.manifest.signature.c_str());
}

void shouldBuildCanonicalOtaMessageWithLowercaseSha256() {
    OtaManifest manifest = validManifest();
    manifest.sha256 = "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF";
    const std::string canonical = ota_signing::buildOtaCanonicalMessage(manifest);
    const std::string expected =
        std::string("home-ai-ota-v1\nesp32dev\n0.2.0\n1126400\n") + kValidSha + "\n";
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), canonical.c_str());
}

void shouldDecodeValidHexAndRejectOddOrNonHexSignature() {
    uint8_t out[8];
    size_t outLen = 0;
    TEST_ASSERT_TRUE(ota_signing::decodeHexBytes("3044aBcD", out, sizeof(out), outLen));
    TEST_ASSERT_EQUAL_UINT32(4, outLen);
    TEST_ASSERT_EQUAL_HEX8(0x30, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0xcd, out[3]);

    TEST_ASSERT_FALSE(ota_signing::decodeHexBytes("304", out, sizeof(out), outLen));
    TEST_ASSERT_FALSE(ota_signing::decodeHexBytes("30zz", out, sizeof(out), outLen));
    TEST_ASSERT_FALSE(ota_signing::decodeHexBytes("", out, sizeof(out), outLen));
    TEST_ASSERT_FALSE(ota_signing::decodeHexBytes("001122334455667788", out, sizeof(out), outLen));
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
    StubOtaSignatureVerifier verifier;
    service.attachUpdater(&updater);
    service.attachSignatureVerifier(&verifier);
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(validTriggerJson(), 1000);
    TEST_ASSERT_TRUE(outcome.accepted);
    TEST_ASSERT_EQUAL(1, verifier.verifyCalls);
    TEST_ASSERT_EQUAL(1, updater.beginCalls);
    TEST_ASSERT_EQUAL(OtaState::DOWNLOADING, service.state());
}

void shouldRejectTriggerWhenSignatureVerifierIsMissing() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    service.attachUpdater(&updater);
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(validTriggerJson(), 1000);
    TEST_ASSERT_FALSE(outcome.accepted);
    TEST_ASSERT_EQUAL_STRING("signature_verifier_missing", outcome.reason);
    TEST_ASSERT_EQUAL(0, updater.beginCalls);
}

void shouldRejectTriggerWhenSignatureVerificationFailsWithoutStartingDownload() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    StubOtaSignatureVerifier verifier;
    verifier.result = false;
    service.attachUpdater(&updater);
    service.attachSignatureVerifier(&verifier);
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(validTriggerJson(), 1000);
    TEST_ASSERT_FALSE(outcome.accepted);
    TEST_ASSERT_EQUAL_STRING("signature_invalid", outcome.reason);
    TEST_ASSERT_EQUAL(1, verifier.verifyCalls);
    TEST_ASSERT_EQUAL(0, updater.beginCalls);
    TEST_ASSERT_EQUAL(OtaState::IDLE, service.state());
}

void shouldRejectTriggerWithStableReason() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    StubOtaSignatureVerifier verifier;
    service.attachUpdater(&updater);
    service.attachSignatureVerifier(&verifier);
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(
        std::string("{\"url\":\"https://192.168.1.4:8443/fw.bin\",\"version\":\"0.2.0\",") +
            "\"target\":\"esp32dev\",\"sizeBytes\":1126400}",
        1000);
    TEST_ASSERT_FALSE(outcome.accepted);
    TEST_ASSERT_EQUAL_STRING("sha256_malformed", outcome.reason);
    TEST_ASSERT_EQUAL(0, updater.beginCalls);
}

void shouldRejectTriggerWhileBusy() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    StubOtaSignatureVerifier verifier;
    service.attachUpdater(&updater);
    service.attachSignatureVerifier(&verifier);
    service.onTriggerPayload(validTriggerJson(), 1000);
    OtaUpdateService::TriggerOutcome second = service.onTriggerPayload(validTriggerJson(), 2000);
    TEST_ASSERT_FALSE(second.accepted);
    TEST_ASSERT_EQUAL_STRING("busy", second.reason);
    TEST_ASSERT_EQUAL(1, updater.beginCalls);
}

void shouldSignalRebootWhenDownloadCompletes() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    StubOtaSignatureVerifier verifier;
    service.attachUpdater(&updater);
    service.attachSignatureVerifier(&verifier);
    service.onTriggerPayload(validTriggerJson(), 1000);
    updater.nextStep = IOtaUpdater::StepResult::COMPLETE_OK;
    TEST_ASSERT_TRUE(service.loop(2000));
    TEST_ASSERT_EQUAL(OtaState::PENDING_REBOOT, service.state());
}

void shouldCooldownOnFailureAndRecoverAfterTimeout() {
    OtaUpdateService service = makeService();
    SpyOtaUpdater updater;
    StubOtaSignatureVerifier verifier;
    service.attachUpdater(&updater);
    service.attachSignatureVerifier(&verifier);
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
    StubOtaSignatureVerifier verifier;
    updater.beginResult = false;
    service.attachUpdater(&updater);
    service.attachSignatureVerifier(&verifier);
    OtaUpdateService::TriggerOutcome outcome = service.onTriggerPayload(validTriggerJson(), 1000);
    TEST_ASSERT_FALSE(outcome.accepted);
    TEST_ASSERT_EQUAL_STRING("updater_begin_failed", outcome.reason);
    TEST_ASSERT_EQUAL(OtaState::COOLDOWN, service.state());
    OtaUpdateService::TriggerOutcome second = service.onTriggerPayload(validTriggerJson(), 2000);
    TEST_ASSERT_FALSE(second.accepted);
    TEST_ASSERT_EQUAL(1, updater.beginCalls);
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
