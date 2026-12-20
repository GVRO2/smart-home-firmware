# Validacao fisica — LEDs indicadores + display OLED (Nelson Node)

Data: 2026-12-20 ~11:50 (horario local do host).
Modo: physical-e2e com autorizacao explicita do usuario (gravacao + commits).

## Escopo

Firmware com indicadores visuais (LED vermelho GPIO 18, LED verde GPIO 19) e
display OLED NFP1315-157B (SSD1315, I2C compartilhado 0x3C) no ESP32 DevKit V1.

## Evidencias coletadas

1. **Gravacao**: esptool conectou com BOOT manual, `Wrote 1036832 bytes`,
   `Hash of data verified`, SUCCESS em 80 s.
2. **Barramento I2C compartilhado**: scan de boot lista
   `devices=0x23,0x3C,0x62 count=3` — BH1750, OLED e SCD40 respondendo
   simultaneamente no mesmo barramento, sem conflito.
3. **Boot novo**: linha `[BOOT] boot_completed` (so existe no firmware novo).
4. **Display renderizando** (video enviado pelo usuario, frames extraidos):
   - Tela de alertas `! ALERTAS !` / `FALHA SENSOR SCD40` com texto alinhado,
     sem deslocamento de colunas — controlador SSD1315 confirmado (nao SH1106).
   - Tela do rosto do Nelson visivel (olhos/boca renderizados).
5. **LEDs**: vermelho e verde acesos conforme estados (vermelho durante falha
   de sensor, verde operacional) — visiveis no video.
6. **Sensores preservados**: DHT22, BH1750 e SCD40 publicando normalmente
   (`co2Ppm` valido, ex.: 846 ppm as 12:02). Radar RCWL-0516 operacional.
7. **MQTT preservado**: publish=success a cada ciclo, contrato inalterado.

## Observacoes / nao-claims

- `data_not_ready` do SCD40 ocorreu por alguns minutos apos o reset (aquecimento);
  o sensor recuperou sozinho e o driver registra `restarts` com autorrecuperacao
  (comportamento pre-existente). Taxa de invalidos pontuais ja existia antes.
- O alerta `FALHA SENSOR SCD40` exibido no video reflete essa janela transitoria
  real — o sistema de alertas reportou um dado verdadeiro, nao um falso positivo
  de logica. A histerese de 3 ciclos consecutivos esta operando como projetado.
- Testes fisicos de perda de Wi-Fi/MQTT e recuperacao NAO foram executados
  nesta rodada (pendentes, requerem derrubar a rede/broker).
- Expressoes de escuta/pensamento NAO implementadas (sem integracao real).
- Alertas ambientais (CO2/temperatura elevados) NAO implementados: o smart-home
  nao define thresholds (ADR-019 sem regras de alerta); infraestrutura pronta.
