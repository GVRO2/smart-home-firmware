# Handoff — Bug crítico: play_audio_url derruba o dispositivo (2026-12-20)

## Resumo

Durante a primeira validação física da rota `play_audio_url` (voz Piper),
o ESP32 **crasha e/ou trava o loop principal** de forma reproduzível.
Nunca foi pego antes porque essa rota nunca havia sido validada em hardware.
`play_tone` NÃO é afetado (caminho separado, validado fisicamente).

## Evidências

1. Log do broker mosquitto ao receber comando de voz:
   - `session taken over` — reboot do dispositivo (crash) ao processar o comando
   - `disconnected: exceeded timeout` ~43 s depois — keepalive morre,
     ou seja, o loop principal para de rodar (deadlock/hang), não é só crash isolado
2. Telemetria MQTT para de sair após o comando de voz; volta com EN/RESET físico
3. nginx servindo o WAV (docker, porta 8099) **não registra nenhum GET** vindo
   do ESP32 — a morte acontece antes/ durante o início do download
4. Serial (quando capturável) mostra reboot completo logo após o comando

## Hipóteses a investigar (em ordem)

1. **Deadlock por stall de HTTP**: playback roda em task separada
   (`playbackTaskEntry` em `src/I2sAudioOutputDriver.cpp` ~linha 265), mas se a
   task segura algum recurso (I2S driver lock?) enquanto bloqueia em
   connect/read, e o loop principal chama o driver em `audioPlaybackService.loop()`,
   o loop morre junto. Verificar o que o loop principal toca no driver e se há
   espera compartilhada. `http.setTimeout(HTTP_TIMEOUT_MS)` cobre read, mas
   o **connect** pode não ter timeout efetivo.
2. **Crash por memória/corrupção na task**: verificar stack size da task de
   playback — HTTPClient + parsing pode estourar stack pequena (WDT/panic).
   Checar com `uxTaskGetStackHighWaterMark` ou log de reset reason
   (`esp_reset_reason()`) no boot — **adicionar log de reset reason no boot
   é o primeiro passo de diagnóstico**.
3. Interação I2S: task escrevendo no I2S enquanto o tone generator também usa.

## Ambiente de reprodução (funcionando)

- WAV de teste pronto: `smart-home/.runtime/audio/messages/voz-teste.wav`
  (mono 16 kHz 16-bit, 8,4 s, pt-BR via Piper)
- Servidor HTTP sem admin: `docker run -d --name nelson-audio-http -p 8099:80 -v //c/Users/KABUM/IdeaProjects/smart-home/.runtime/audio/messages:/usr/share/nginx/html:ro nginx:alpine`
- Publish CORRETO (bash, nunca PowerShell — quoting mutila o JSON):
  ```bash
  docker exec home-ai-mosquitto mosquitto_pub -h localhost -u room-observer-backend -P <senha> \
    -t "home/bedroom/esp32-bedroom-01/audio/command" \
    -m '{"commandId":"X","type":"play_audio_url","audioUrl":"http://192.168.1.2:8099/voz-teste.wav","format":"wav","volume":80,"expiresAt":"<futuro>","source":"debug"}'
  ```
- Monitoramento sem COM3: usuário MQTT `observer` lê `home/#`
  (audio/status, environment). Senhas em `smart-home/.runtime/mosquitto/auth/credentials.json`

## Armadilhas já resolvidas — não perder tempo

- **PowerShell 5.1 mutila aspas de JSON ao passar para comandos nativos** →
  usar bash para publicar. Sintoma: `command=rejected reason=invalid_json`.
- **Processos python zumbis seguram a COM3** e comem os bytes (capturas saem
  vazias sem erro). Antes de capturar serial: matar `python.exe` com
  `serial`/`sercap` na command line. Captura funcional:
  `C:\Users\KABUM\.platformio\penv\Scripts\python.exe` + pyserial, ver
  `/tmp/sercap.py` (recriar: abre COM3 115200, grava bytes em cap.log por N s).
- Windows Firewall NÃO é o problema para portas publicadas pelo Docker
  (regra "Docker Desktop Backend" existe, rede Private).
- mosquitto está bindado em `192.168.1.2:1883` (IP atual do PC; era .3 antes —
  DHCP mudou. **Recomendado: reserva DHCP no roteador**). Secrets.h agora .2.

## Estado do firmware no dispositivo

Commit `e23ed5c` (origin/main) + Secrets.h alterado localmente para
broker 192.168.1.2 (NÃO commitado — arquivo gitignored). Inclui:
tons de notificação locais + amplitude corrigida 16000 (não confirmada
fisicamente ainda — testar com play_tone volume 70 na próxima sessão).

## Próximos passos sugeridos

1. Adicionar `esp_reset_reason()` no log de boot + capturar serial limpo
   durante reprodução do crash → distingue panic/WDT de deadlock
2. Reproduzir com WAV pequeno (1 s) para reduzir variáveis
3. Corrigir causa raiz + teste nativo se possível + flash + validação
4. Só então: validação end-to-end da voz Piper (backend pipeline
   `docs/audio/audio-message-pipeline.md` está IMPLEMENTED pendente
   dessa validação física)
5. Validar amplitude do tom (play_tone volume 70) — rápido, independente
