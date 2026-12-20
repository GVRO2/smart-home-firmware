# ADR-0005 - Pinagem e leitura dos sensores adicionais (movimento, som e CO2)

## Status

Proposed (2026-12-19; aguardando aceite do dono)

## Contexto

O mapa de hardware informado pelo dono em 2026-12-19 inclui, alem do DHT22 e do
BH1750:

| GPIO | Componente | Funcao |
|---|---|---|
| 21 / 22 | SCD40 | CO2 por I2C (`0x62`), mesmo barramento do BH1750 |
| 27 | (reservado) | Sem sensor: o AM312 constava do mapa por engano e o dono confirmou que nao o possui |
| 32 | RCWL-0516 | Movimento por radar |
| 34 | (reservado) | Sem sensor: o dono confirmou que nao possui sensor de som |

O firmware lia o GPIO 27 com `pinMode(INPUT)` e marcava a leitura sempre como
valida. Sem o AM312 conectado, o nivel de um pino solto ia para o payload MQTT
como `presenceDetected` e era persistido pelo backend, violando a regra de nao
inventar leituras. O GPIO 32 e o SCD40 nao existiam no firmware e o GPIO 34 era
apenas uma constante sem leitura. O contrato MQTT de medicao do backend nao tem
campo de CO2.

## Decisao

1. GPIO 27 (AM312) e GPIO 32 (RCWL-0516) sao lidos em duas amostras: pull-up e
   depois pull-down internos. Saida ativa do sensor vence os pulls; linha solta
   os acompanha (`floating`). Niveis opostos aos dois pulls indicam transicao
   entre amostras (`inconsistent`). So `driven_low`/`driven_high` sao validos.
2. Nao ha sensor de presenca instalado. `PRESENCE_SENSOR_INSTALLED = false`
   desliga a leitura do GPIO 27 e `presenceDetected` nao e publicado. O contrato
   MQTT nao muda: o campo ja e opcional. Instalar um PIR exige ligar a flag e
   validar fisicamente. O RCWL-0516 nao substitui o PIR neste marco.
3. Nao ha sensor de som: `SOUND_SENSOR_INSTALLED = false` desliga a amostragem do
   GPIO 34. RCWL-0516 e SCD40 sao somente diagnostico serial (`diagnostic_only=true`).
   Publicar esses valores exige mudanca de contrato MQTT/backend (ADR-0002) e
   esta fora do marco `ROOM_OBSERVER_PHYSICAL_E2E_POC_VALIDATED`.
4. Sensores com deteccao de linha devem usar GPIO com pull interno (< 34).
5. O SCD40 usa o protocolo Sensirion implementado sem biblioteca externa
   (`Scd4xProtocol.h`, testado em `test_scd4x_protocol.cpp`): CRC-8 0x31/0xFF,
   medicao periodica, `get_data_ready_status` antes de `read_measurement`, e
   CO2 = 0 tratado como leitura invalida. O boot lista os enderecos I2C presentes.
6. O boot le o numero de serie do SCD40 (prova de que `0x62` e um SCD4x). Apos
   3 ciclos seguidos sem dado, o firmware pergunta pelo numero de serie, que so
   responde com o sensor ocioso: se responder, o sensor reiniciou sozinho (ex.:
   queda de alimentacao no pico de corrente da medicao) e a medicao periodica e
   religada (`sensor_was_idle_restarted`, contador `restarts`); se recusar, ele
   segue medindo sem entregar dado (`data_not_ready_while_periodic`).

## Consequencias

- Sensor ausente ou fio solto deixa de gerar dado falso.
- Revisao 2026-12-19: o teste guiado mostrou GPIO 27 sempre `line_floating` e o
  dono confirmou que nao possui o AM312; o mapa foi corrigido.
- Revisao 2026-12-19: GPIO 34 lia perto de 0 V e o dono confirmou que nao possui
  sensor de som; o mapa foi corrigido. Inventario real: DHT22, BH1750, SCD40,
  RCWL-0516 e MAX98357A + alto-falante.
- Um AM312/RCWL de saida open-drain nao seria detectado como dirigido; os
  modulos usados tem saida ativa 3.3 V.
- O som nao tem prova de conexao por software (GPIO 34 sem pull interno).
- Ausencia de ACK em `0x62` desativa o SCD40 sem afetar o BH1750.
- Nada aqui e validacao fisica: cada sensor precisa de teste fisico com evidencia.
