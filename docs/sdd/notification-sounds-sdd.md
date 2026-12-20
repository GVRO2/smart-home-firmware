# SDD — Sons de Notificação do Nelson Node

Status: DRAFT aguardando aprovação do dono do projeto.
Data: 2026-12-20.

## 1. Contexto e problema

O Nelson Node possui saída de áudio funcional (MAX98357A/I2S), validada
fisicamente em 2026-12-20 com `play_tone` remoto. Hoje o áudio é
exclusivamente reativo a comandos MQTT. Este documento especifica sons de
notificação gerados localmente pelo firmware em resposta a eventos reais do
dispositivo.

Inclui correção de bug confirmada: a amplitude do gerador de tom atual é
~9% da escala digital (3000/32767), inaudível em ambiente normal mesmo com
volume 100.

## 2. Regras de ouro (invariantes)

1. **Nenhum som sem evento real** — mesma disciplina do display: toda
   notificação sonora deriva de estado medido/verificado, nunca de evento
   fictício.
2. **O quarto é um ambiente de sono** — o dispositivo mora num quarto.
   Silêncio noturno é a prioridade máxima, acima de qualquer notificação.
3. **Notificação não interrompe o Nelson** — se o Nelson estiver falando/
   reproduzindo áudio por comando MQTT, notificações esperam ou são
   descartadas, nunca se sobrepõem.
4. **Tudo versionado em config** — volumes, frequências, durações, janelas
   e cooldowns vivem em `AppConfig.h` com valores padrão documentados aqui.
5. **Não bloqueante** — a geração de som usa o driver existente (loop
   não bloqueante); nenhum delay é introduzido.
6. **Falha de áudio não afeta sensores** — o subsistema de notificação é
   opcional por construção, como o display.

## 3. Catálogo de eventos sonoros

| ID | Evento (fonte real) | Som proposto | Prioridade |
|---|---|---|---|
| BOOT_OK | Boot concluído com Wi-Fi+MQTT (`boot_completed`) | 2 notas ascendentes curtas (880→1175 Hz, 120 ms cada) | baixa |
| ALERT_ENV | CO2 ou temperatura acima do threshold (transição para alerta) | 3 notas médias (660 Hz, 150 ms, intervalo 100 ms) | alta |
| ALERT_SENSOR | Falha persistente de sensor (transição para sensorFault) | 2 notas graves descendentes (440→330 Hz, 200 ms) | média |
| CONNECTIVITY_LOST | Falha de conectividade prolongada (transição) | 1 nota grave longa (330 Hz, 400 ms) | média |
| CONNECTIVITY_RECOVERED | Reconexão após falha prolongada | 2 notas ascendentes (440→660 Hz, 120 ms) | baixa |

Notas são senoides no gerador existente; melodias são sequências de tons
com gaps, implementadas como fila interna de "passos de tom" no módulo de
notificação — sem novas dependências.

### O que NÃO tem som (decisão explícita)

- Publicações de medição (seria ruído contínuo).
- Movimento do radar (seria ruído frequente; uso futuro como opção).
- Alertas que aparecem durante boot (transições só contam após boot concluído).

## 4. Detecção de eventos

Os eventos são **transições**, não níveis: cada som dispara apenas na borda
(alerta inativo→ativo), nunca repetidamente enquanto a condição persistir.
A mesma máquina de `NodeStatus` já mantida no loop principal alimenta o
`NotificationSoundService`; nenhuma leitura adicional de sensor.

Cooldown por evento: mesmo que a condição oscile, o mesmo evento não toca
mais de uma vez por `NOTIFY_COOLDOWN_MS` (padrão 10 min para ALERT_ENV,
5 min para os demais).

## 5. Silêncio noturno

Janela configurável `NOTIFY_QUIET_START_HHMM`/`NOTIFY_QUIET_END_HHMM`
(padrão 22:00–07:00, horário local derivado do NTP já sincronizado):

- Durante a janela: **nenhum** som de notificação toca, incluindo ALERT_ENV.
- Justificativa: CO2 alto às 3h não exige ação imediata; o display/LED
  continuam informando visualmente.
- Se NTP não estiver sincronizado, o horário é desconhecido e a regra é
  conservadora: sons de prioridade baixa não tocam; média/alta tocam.
- Config adicional `NOTIFY_NEVER_QUIET_CRITICAL` reservada para futuro
  evento crítico real (ex.: sensor de fumaça), sem implementação agora.

## 6. Precedência e interação com áudio comandado

- Se `audioPlaybackService.isPlaying()` (música/fala do Nelson): notificação
  é adiada até o fim do áudio, com expiração de 30 s (descarta se expirar).
- `stop_audio` remoto não cancela melodias de notificação já em curso?
  — decisão: cancela sim; stop é ordem explícita de silêncio.
- Volume das notificações: `NOTIFY_VOLUME` próprio (padrão 80), independente
  do volume de músicas.

## 7. Correção de amplitude (bug confirmado)

`I2sAudioOutputDriver::loop` gera seno com amplitude 3000/32767 (~9%).
Correção: amplitude base 16000 (~49%) escalada pelo volume — sem clipping
porque o seno é limitado em ±amplitude. Validar com tom de teste a volume
60 em ambiente normal: deve ser claramente audível a 2 m.

## 8. Arquitetura

```
NodeStatus (loop principal)
      │ transições detectadas por
      ▼
NotificationSoundService  ── fila de passos de tom (puro, testável nativamente)
      │ usa
      ▼
I2sAudioOutputDriver (existente, sem mudança de contrato)
```

- `NotificationSoundLogic.h` — máquina pura: dado (status anterior, status
  atual, nowMs, hora local ou desconhecida, playing externo) → ações
  (iniciar melodia X / descartar / adiar). Totalmente testável no native.
- `NotificationSoundService` — driver fino sobre o serviço de áudio.
- Config em `AppConfig.h`: frequências/durações de cada evento, volume,
  janela noturna, cooldowns.

## 9. Testes obrigatórios

- Nativos: detecção de transição (não repete em nível), cooldown, janela
  noturna (dentro/fora/borda), comportamento sem NTP, adiamento durante
  áudio externo, expiração de 30 s, cancelamento por stop_audio.
- Gates existentes (contrato de áudio, segurança, docs) devem continuar
  verdes; `check-audio-security` será revisto porque o escopo passa a
  incluir geração local de som — sem microfone/wake word, inalterado.
- Físico (com autorização): audibilidade do tom corrigido a volume 60;
  boot chime; disparo real de ALERT_ENV induzindo CO2 (respirar perto do
  sensor) — sem simular hardware.

## 10. Fora de escopo

- Voz/fala do Nelson (depende de integração futura).
- Microfone, wake word, privacidade — inalterado, inexistente.
- Som para movimento do radar (opção futura, default off).
- Músicas/streams como notificação (somente tons gerados localmente).

## 11. Backlog derivado

- Implementar `NotificationSoundLogic` + testes nativos.
- Corrigir amplitude do gerador de tom.
- Integrar no main loop e validar gates.
- Flash + validação física com evidências.
