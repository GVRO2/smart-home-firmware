#include <unity.h>

#include <set>
#include <string>

#include "identity/BootIdentity.h"
#include "identity/DeviceIdentity.h"
#include "identity/FirmwareIdentity.h"

// T5 — device/firmware identity core. Pure logic tests: bootId uniqueness,
// sequence monotonicity per boot, reboot semantics (new bootId, sequence
// restarts), stable IDs without secrets.

void shouldGenerateDistinctBootIdsAcrossBoots() {
    BootIdentity firstBoot(0x00000001u, 0xAAAA0001u);
    BootIdentity secondBoot(0x00000002u, 0xAAAA0002u);

    TEST_ASSERT_TRUE(firstBoot.bootId() != secondBoot.bootId());
}

void shouldGenerateUniqueBootIdsAcrossManyBoots() {
    std::set<std::string> seen;
    for (uint32_t i = 0; i < 256; ++i) {
        BootIdentity boot(i, 0x5A5A0000u + i * 2654435761u);
        TEST_ASSERT_TRUE(seen.insert(boot.bootId()).second);
    }
}

void shouldFormatBootIdAsLowercaseHexOf16Chars() {
    BootIdentity boot(0x00000000u, 0x00000000u);
    const std::string& id = boot.bootId();
    TEST_ASSERT_EQUAL_UINT32(16u, static_cast<uint32_t>(id.size()));
    for (char c : id) {
        TEST_ASSERT_TRUE((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
    }
}

void shouldStartSequenceAtOneAndIncrementMonotonically() {
    BootIdentity boot(1u, 2u);
    TEST_ASSERT_EQUAL_UINT32(0u, boot.currentSequence());
    uint32_t previous = 0;
    for (int i = 0; i < 100; ++i) {
        uint32_t next = boot.nextSequence();
        TEST_ASSERT_TRUE(next > previous);
        previous = next;
    }
    TEST_ASSERT_EQUAL_UINT32(100u, previous);
    TEST_ASSERT_EQUAL_UINT32(100u, boot.currentSequence());
}

void shouldRestartSequenceOnNewBoot() {
    BootIdentity firstBoot(10u, 20u);
    firstBoot.nextSequence();
    firstBoot.nextSequence();

    BootIdentity secondBoot(11u, 21u);
    TEST_ASSERT_EQUAL_UINT32(1u, secondBoot.nextSequence());
}

void shouldExposeStableDeviceIdentityWithoutSecrets() {
    DeviceIdentity identity("esp32-bedroom-01", "bedroom");
    TEST_ASSERT_EQUAL_STRING("esp32-bedroom-01", identity.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bedroom", identity.room().c_str());
}

void shouldExposeNonEmptyFirmwareVersion() {
    FirmwareIdentity firmware;
    TEST_ASSERT_TRUE(firmware.firmwareVersion().size() >= 5);
    TEST_ASSERT_TRUE(firmware.firmwareVersion().find('.') != std::string::npos);
}

void shouldNotEmbedCommitIdWhenBuildFlagIsAbsent() {
    FirmwareIdentity firmware;
    TEST_ASSERT_FALSE(firmware.hasCommitId());
}
