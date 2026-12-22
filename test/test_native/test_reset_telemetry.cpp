// Native tests for reset telemetry (nelson idea #7): stable machine-readable
// names for esp_reset_reason() raw codes plus RTC boot-counter semantics.
// The module is platform-pure: the raw reason and the persisted counter are
// injected, so all logic is testable off-device.
#include <unity.h>

#include <cstring>
#include <string>

#include "system/ResetTelemetry.h"

void shouldMapAllEsp32ResetReasonsToStableNames() {
    TEST_ASSERT_EQUAL_STRING("unknown", resettelemetry::causeName(0));
    TEST_ASSERT_EQUAL_STRING("poweron", resettelemetry::causeName(1));
    TEST_ASSERT_EQUAL_STRING("ext", resettelemetry::causeName(2));
    TEST_ASSERT_EQUAL_STRING("sw", resettelemetry::causeName(3));
    TEST_ASSERT_EQUAL_STRING("panic", resettelemetry::causeName(4));
    TEST_ASSERT_EQUAL_STRING("int_wdt", resettelemetry::causeName(5));
    TEST_ASSERT_EQUAL_STRING("task_wdt", resettelemetry::causeName(6));
    TEST_ASSERT_EQUAL_STRING("wdt", resettelemetry::causeName(7));
    TEST_ASSERT_EQUAL_STRING("deepsleep", resettelemetry::causeName(8));
    TEST_ASSERT_EQUAL_STRING("brownout", resettelemetry::causeName(9));
    TEST_ASSERT_EQUAL_STRING("sdio", resettelemetry::causeName(10));
}

void shouldNeverCrashOrReturnEmptyOnUnknownCodes() {
    // forward compatibility: future ESP-IDF versions may add codes
    const char* name = resettelemetry::causeName(42);
    TEST_ASSERT_NOT_NULL(name);
    TEST_ASSERT_TRUE(strlen(name) > 0);
    TEST_ASSERT_EQUAL_STRING("code_42", name);
    const char* neg = resettelemetry::causeName(-3);
    TEST_ASSERT_EQUAL_STRING("unknown", neg);
}

void shouldClassifyBrownoutAndPowerOnForOperators() {
    // operator-facing classification: brownout is the electrical-instability
    // signal, watchdogs are software-hang signals — they must be distinguishable
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::Brownout),
                          static_cast<int>(resettelemetry::classify(9)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::PowerCycle),
                          static_cast<int>(resettelemetry::classify(1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::Watchdog),
                          static_cast<int>(resettelemetry::classify(5)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::Watchdog),
                          static_cast<int>(resettelemetry::classify(6)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::Watchdog),
                          static_cast<int>(resettelemetry::classify(7)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::Crash),
                          static_cast<int>(resettelemetry::classify(4)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::Planned),
                          static_cast<int>(resettelemetry::classify(3)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::Planned),
                          static_cast<int>(resettelemetry::classify(8)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(resettelemetry::CauseClass::Other),
                          static_cast<int>(resettelemetry::classify(2)));
}

void shouldIncrementBootCounterAcrossResetsButResetOnPowerOn() {
    // RTC memory survives software/watchdog/brownout resets but not power loss.
    // The injected semantics: on poweron the counter restarts at 1; on any
    // other cause it increments the persisted value.
    uint32_t persisted = 0;  // freshly powered hardware reads zeroed RTC memory
    TEST_ASSERT_EQUAL_UINT32(1, resettelemetry::nextBootCount(persisted, 1));   // poweron: 0 -> 1
    persisted = 1;
    TEST_ASSERT_EQUAL_UINT32(2, resettelemetry::nextBootCount(persisted, 9));   // brownout: increments
    TEST_ASSERT_EQUAL_UINT32(3, resettelemetry::nextBootCount(persisted + 1, 7));  // wdt: increments
    // after a real power cycle the memory is zeroed again — even if it held 41
    TEST_ASSERT_EQUAL_UINT32(1, resettelemetry::nextBootCount(0, 1));
}

void shouldFormatBootEventSuffixWithCauseAndCount() {
    std::string suffix = resettelemetry::bootEventSuffix(9, 3);
    TEST_ASSERT_EQUAL_STRING("resetReason=brownout bootCount=3", suffix.c_str());
}
