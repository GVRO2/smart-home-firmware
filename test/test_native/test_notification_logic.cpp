#include <unity.h>

#include "NotificationSoundLogic.h"

namespace {

NotifySnapshot baseSnapshot() {
    NotifySnapshot s;
    s.bootCompleted = true;
    return s;
}

NotifyDetector primedDetector() {
    // Prime with a stable snapshot so edges are detected from a known baseline.
    NotifyDetector d;
    d.detect(baseSnapshot(), 1000);
    return d;
}

}  // namespace

// ---- Melody tables match the SDD catalog ----

void shouldHaveSdMelodyShapes() {
    TEST_ASSERT_EQUAL(2, melodyFor(NotifyEvent::BootOk).steps);
    TEST_ASSERT_EQUAL(3, melodyFor(NotifyEvent::AlertEnv).steps);
    TEST_ASSERT_EQUAL(2, melodyFor(NotifyEvent::AlertSensor).steps);
    TEST_ASSERT_EQUAL(1, melodyFor(NotifyEvent::ConnectivityLost).steps);
    TEST_ASSERT_EQUAL(2, melodyFor(NotifyEvent::ConnectivityRecovered).steps);
    TEST_ASSERT_EQUAL(0, melodyFor(NotifyEvent::None).steps);
}

// ---- Transition detection ----

void shouldFireOnBootCompletionEdge() {
    NotifyDetector d;
    NotifySnapshot s;
    s.bootCompleted = false;
    TEST_ASSERT_EQUAL((int)NotifyEvent::None, (int)d.detect(s, 100));
    s.bootCompleted = true;
    TEST_ASSERT_EQUAL((int)NotifyEvent::BootOk, (int)d.detect(s, 200));
    // steady level never repeats
    TEST_ASSERT_EQUAL((int)NotifyEvent::None, (int)d.detect(s, 300));
    TEST_ASSERT_EQUAL((int)NotifyEvent::None, (int)d.detect(s, 400));
}

void shouldFireAlertEnvOnlyOnEdge() {
    NotifyDetector d = primedDetector();
    NotifySnapshot s = baseSnapshot();
    s.alertEnvActive = true;
    TEST_ASSERT_EQUAL((int)NotifyEvent::AlertEnv, (int)d.detect(s, 2000));
    // level persists -> no repeat, even long after
    TEST_ASSERT_EQUAL((int)NotifyEvent::None, (int)d.detect(s, 3000));
    TEST_ASSERT_EQUAL((int)NotifyEvent::None, (int)d.detect(s, 900000));
}

void shouldNotFireBeforeBootCompletes() {
    NotifyDetector d;
    NotifySnapshot s;  // bootCompleted = false
    s.alertEnvActive = true;
    s.sensorFault = true;
    TEST_ASSERT_EQUAL((int)NotifyEvent::None, (int)d.detect(s, 100));
    NotifySnapshot booting;
    booting.bootCompleted = false;
    TEST_ASSERT_EQUAL((int)NotifyEvent::None, (int)d.detect(booting, 200));
}

void shouldRespectAlertEnvCooldownOnOscillation() {
    NotifyDetector d = primedDetector();
    NotifySnapshot on = baseSnapshot();
    on.alertEnvActive = true;
    NotifySnapshot off = baseSnapshot();

    TEST_ASSERT_EQUAL((int)NotifyEvent::AlertEnv, (int)d.detect(on, 2000));
    d.detect(off, 3000);
    // re-entry within 10 min cooldown -> suppressed
    TEST_ASSERT_EQUAL((int)NotifyEvent::None, (int)d.detect(on, 4000));
    d.detect(off, 5000);
    // after cooldown -> fires again
    TEST_ASSERT_EQUAL((int)NotifyEvent::AlertEnv, (int)d.detect(on, 2000 + 601000));
}

void shouldFireConnectivityLostAndRecovered() {
    NotifyDetector d = primedDetector();
    NotifySnapshot s = baseSnapshot();
    s.connectivityFaultProlonged = true;
    TEST_ASSERT_EQUAL((int)NotifyEvent::ConnectivityLost, (int)d.detect(s, 2000));
    s.connectivityFaultProlonged = false;
    TEST_ASSERT_EQUAL((int)NotifyEvent::ConnectivityRecovered, (int)d.detect(s, 3000));
}

void shouldPickHighestPriorityWhenMultipleEdges() {
    NotifyDetector d = primedDetector();
    NotifySnapshot s = baseSnapshot();
    s.alertEnvActive = true;
    s.sensorFault = true;
    // both edges in the same cycle: AlertEnv (priority 3) wins over AlertSensor (2)
    TEST_ASSERT_EQUAL((int)NotifyEvent::AlertEnv, (int)d.detect(s, 2000));
}

// ---- Quiet window ----

void shouldComputeQuietWindowCorrectly() {
    QuietWindow w;  // 01:00-10:00 UTC (== 22:00-07:00 Brazil)
    TEST_ASSERT_FALSE(isQuietTime(w, 59));    // 00:59
    TEST_ASSERT_TRUE(isQuietTime(w, 60));     // 01:00 boundary in
    TEST_ASSERT_TRUE(isQuietTime(w, 300));    // 05:00
    TEST_ASSERT_FALSE(isQuietTime(w, 600));   // 10:00 boundary out
    TEST_ASSERT_FALSE(isQuietTime(w, 720));   // noon
    TEST_ASSERT_FALSE(isQuietTime(w, -1));    // unknown time is never quiet
}

void shouldHandleWraparoundWindow() {
    QuietWindow w;
    w.startMinUtc = 1380;  // 23:00
    w.endMinUtc = 360;     // 06:00
    TEST_ASSERT_TRUE(isQuietTime(w, 1400));
    TEST_ASSERT_TRUE(isQuietTime(w, 0));
    TEST_ASSERT_TRUE(isQuietTime(w, 359));
    TEST_ASSERT_FALSE(isQuietTime(w, 360));
    TEST_ASSERT_FALSE(isQuietTime(w, 720));
}

// ---- Quiet policy ----

void shouldBlockEverythingInsideQuietWindow() {
    TEST_ASSERT_FALSE(quietPolicyAllows(NotifyEvent::AlertEnv, true, true));
    TEST_ASSERT_FALSE(quietPolicyAllows(NotifyEvent::AlertSensor, true, true));
    TEST_ASSERT_FALSE(quietPolicyAllows(NotifyEvent::BootOk, true, true));
}

void shouldAllowEverythingOutsideQuietWhenTimeKnown() {
    TEST_ASSERT_TRUE(quietPolicyAllows(NotifyEvent::AlertEnv, false, true));
    TEST_ASSERT_TRUE(quietPolicyAllows(NotifyEvent::BootOk, false, true));
}

void shouldSuppressLowPriorityWhenTimeUnknown() {
    // no NTP: low-priority sounds (boot, recovered) are suppressed...
    TEST_ASSERT_FALSE(quietPolicyAllows(NotifyEvent::BootOk, false, false));
    TEST_ASSERT_FALSE(quietPolicyAllows(NotifyEvent::ConnectivityRecovered, false, false));
    // ...but medium/high priority still play
    TEST_ASSERT_TRUE(quietPolicyAllows(NotifyEvent::AlertEnv, false, false));
    TEST_ASSERT_TRUE(quietPolicyAllows(NotifyEvent::AlertSensor, false, false));
    TEST_ASSERT_TRUE(quietPolicyAllows(NotifyEvent::ConnectivityLost, false, false));
}

// ---- Cooldown table sanity ----

void shouldHaveCooldownsPerSdd() {
    TEST_ASSERT_EQUAL(600000, cooldownFor(NotifyEvent::AlertEnv));
    TEST_ASSERT_EQUAL(300000, cooldownFor(NotifyEvent::AlertSensor));
    TEST_ASSERT_EQUAL(0, cooldownFor(NotifyEvent::BootOk));
}
