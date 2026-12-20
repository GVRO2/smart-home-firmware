#pragma once

#include <Arduino.h>

#include "AudioPlaybackService.h"
#include "NotificationSoundLogic.h"
#include "NodeStatus.h"

// Thin non-blocking driver over I2sAudioOutputDriver that plays local
// notification melodies per docs/sdd/notification-sounds-sdd.md.
// All decision logic lives in NotificationSoundLogic.h (native-tested);
// this class only sequences melody steps using the tone generator.

class NotificationSoundService {
  public:
    void begin(I2sAudioOutputDriver* driver, uint8_t volume) {
        driver_ = driver;
        volume_ = volume;
    }

    void setVolume(uint8_t volume) { volume_ = volume; }

    bool isNotificationPlaying() const { return playing_; }

    // Called every loop. externalPlaying = AudioPlaybackService.isPlaying()
    // minutesOfDayUtc: 0..1439, or -1 when NTP time is unknown.
    void loop(const NodeStatus& status, bool alertEnvActive, bool externalPlaying,
              unsigned long nowMs, int minutesOfDayUtc, const QuietWindow& quietWindow) {
        if (driver_ == nullptr) return;

        if (playing_) {
            if (externalPlaying) {
                // External stop/command silenced the device underneath us.
                cancel();
            } else if ((long)(nowMs - stepEndsAtMs_) >= 0) {
                advanceStep(nowMs);
            }
            return;  // never re-detect while a melody is mid-flight
        }

        // Pending deferred event?
        if (pendingEvent_ != NotifyEvent::None) {
            if ((nowMs - deferredAtMs_) > 30000) {
                pendingEvent_ = NotifyEvent::None;  // expired per SDD
            } else if (!externalPlaying) {
                startMelody(pendingEvent_, nowMs);
                pendingEvent_ = NotifyEvent::None;
            }
        }

        NotifySnapshot snap = snapshotFromStatus(status, alertEnvActive);
        NotifyEvent event = detector_.detect(snap, nowMs);
        if (event == NotifyEvent::None) return;

        const bool timeKnown = minutesOfDayUtc >= 0;
        const bool quietNow = timeKnown && isQuietTime(quietWindow, minutesOfDayUtc);
        if (!quietPolicyAllows(event, quietNow, timeKnown)) return;

        if (externalPlaying) {
            if (pendingEvent_ == NotifyEvent::None || priorityOf(event) > priorityOf(pendingEvent_)) {
                pendingEvent_ = event;
                deferredAtMs_ = nowMs;
            }
            return;
        }
        startMelody(event, nowMs);
    }

    void cancel() {
        playing_ = false;
        melody_.steps = 0;
        stepIndex_ = 0;
    }

  private:
    void startMelody(NotifyEvent event, unsigned long nowMs) {
        melody_ = melodyFor(event);
        if (melody_.steps == 0) return;
        playing_ = true;
        stepIndex_ = 0;
        playStep(nowMs);
        Serial.print(F("[NOTIFY] event="));
        Serial.print(static_cast<int>(event));
        Serial.println(F(" melody_start"));
    }

    void playStep(unsigned long nowMs) {
        driver_->startTone(melody_.freqHz[stepIndex_], melody_.durationMs[stepIndex_], volume_, nowMs);
        stepEndsAtMs_ = nowMs + melody_.durationMs[stepIndex_] + melody_.gapMs[stepIndex_];
    }

    void advanceStep(unsigned long nowMs) {
        stepIndex_++;
        if (stepIndex_ >= melody_.steps) {
            playing_ = false;
            return;
        }
        playStep(nowMs);
    }

    I2sAudioOutputDriver* driver_ = nullptr;
    uint8_t volume_ = 80;
    NotifyDetector detector_;
    NotifyEventTimes melody_{};
    uint8_t stepIndex_ = 0;
    bool playing_ = false;
    unsigned long stepEndsAtMs_ = 0;
    NotifyEvent pendingEvent_ = NotifyEvent::None;
    unsigned long deferredAtMs_ = 0;
};
