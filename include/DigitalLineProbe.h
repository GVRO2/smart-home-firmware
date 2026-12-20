#pragma once

#include "PresenceReading.h"

// Estado eletrico de uma linha digital de sensor de movimento (PIR opcional, RCWL-0516).
//
// O ESP32 le a linha duas vezes: uma com pull-up interno e outra com pull-down
// interno. Uma saida ativa do sensor vence os dois resistores internos (~45k);
// uma linha solta (sensor ausente ou fio solto) acompanha o resistor. Assim o
// firmware nao publica um nivel de pino flutuante como se fosse leitura real.
enum class DigitalLineState {
    DrivenLow,
    DrivenHigh,
    Floating,
    Inconsistent
};

inline DigitalLineState classifyDigitalLine(bool highWithPullUp, bool highWithPullDown) {
    if (highWithPullUp && !highWithPullDown) {
        return DigitalLineState::Floating;
    }
    if (!highWithPullUp && highWithPullDown) {
        // O sinal mudou entre as duas amostras; descartar este ciclo.
        return DigitalLineState::Inconsistent;
    }
    return highWithPullUp ? DigitalLineState::DrivenHigh : DigitalLineState::DrivenLow;
}

inline PresenceReading presenceFromLineState(DigitalLineState state) {
    PresenceReading reading;
    reading.isValid = state == DigitalLineState::DrivenLow || state == DigitalLineState::DrivenHigh;
    reading.presenceDetected = state == DigitalLineState::DrivenHigh;
    return reading;
}

inline const char* digitalLineStateToString(DigitalLineState state) {
    switch (state) {
        case DigitalLineState::DrivenLow:
            return "driven_low";
        case DigitalLineState::DrivenHigh:
            return "driven_high";
        case DigitalLineState::Floating:
            return "floating";
        case DigitalLineState::Inconsistent:
            return "inconsistent";
    }
    return "inconsistent";
}
