# Firmware Hardware Wiring

## Hardware atual

- ESP32 DevKit V1.
- DHT22/AM2302.
- BH1750/GY-302.
- SCD40 (CO2), mesmo barramento I2C do BH1750.
- RCWL-0516 e MAX98357A (ver secoes abaixo).
- GPIO 27 (PIR) e GPIO 34 (som) reservados; nenhum sensor instalado neles.

## BH1750 / GY-302

| BH1750/GY-302 | ESP32 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO 21 |
| SCL | GPIO 22 |
| ADDR | GND |

Endereco oficial: `0x23`. Se ADDR for ligado em 3V3, o endereco vira `0x5C` e o firmware deve ser alterado com docs e testes.

## SCD40 (CO2) - barramento I2C compartilhado

| SCD40 | ESP32 |
|---|---|
| VDD | 3V3 |
| GND | GND |
| SDA | GPIO 21 (junto com BH1750) |
| SCL | GPIO 22 (junto com BH1750) |

Endereco fixo: `0x62`. O SCD40 e o BH1750 ficam em paralelo no mesmo SDA/SCL;
os resistores de pull-up dos dois modulos ficam em paralelo, o que e aceitavel
a 100 kHz. O SCD40 tem picos de corrente de ~200 mA durante a medicao: usar
fios curtos e GND comum. No boot o firmware lista os enderecos que respondem
(`[I2C] scan ... devices=0x23,0x62`) e imprime `[SCD40]` a cada ciclo apenas
como diagnostico (ADR-0005): CO2 ainda nao faz parte do contrato MQTT.

## LEDs indicadores externos

| LED | ESP32 |
|---|---|
| LED vermelho (anodo via resistor) | GPIO 18 |
| LED verde (anodo via resistor) | GPIO 19 |
| catodo de ambos | GND |

Polaridade convencional, acionamento em nivel HIGH, resistor em serie em cada
LED. Funcoes provisionais: o verde indica estado operacional (boot, conectividade,
audio) e o vermelho indica falhas reais (sensores, conectividade, critica).
GPIOs 18/19 sao pinos seguros de saida, sem funcao de strapping.

## Display OLED (NFP1315-157B, controlador SSD1315)

| OLED | ESP32 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO 21 (mesmo barramento BH1750 + SCD40) |
| SCL | GPIO 22 (mesmo barramento BH1750 + SCD40) |

Endereco esperado `0x3C` (alternativo `0x3D`, o firmware procura os dois).
O painel NFP1315 usa controlador SSD1315 (compativel com comandos SSD1306;
U8g2 tem driver nativo). Se a validacao fisica mostrar colunas deslocadas,
o painel e SH1106: ajustar `OLED_CONTROLLER_SH1106` em AppConfig.h.
Barramento compartilhado com BH1750 (`0x23`) e SCD40 (`0x62`) a 100 kHz;
o display e opcional — ausencia ou falha dele nao interrompe a coleta ambiental.

## DHT22 / AM2302

| DHT22/AM2302 | ESP32 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| DATA | GPIO 4 |

Sensor cru deve usar resistor pull-up de 4.7k a 10k entre DATA e 3V3. Modulos prontos podem ja incluir pull-up.

## Audio - MAX98357A I2S

| MAX98357A | ESP32 |
|---|---|
| VIN | 5V/VIN |
| GND | GND |
| BCLK/SCK | GPIO 26 |
| LRC/WS | GPIO 25 |
| DIN | GPIO 33 |
| SD | nao conectar na POC atual |
| SPK+ | positivo do alto-falante |
| SPK- | negativo do alto-falante |

O pino SD do MAX98357A e shutdown/enable (nao data input) e deve ser deixado desconectado na POC atual para que o chip utilize seu pull-up interno e opere sempre habilitado. O pino DIN e o data input e deve ser conectado ao GPIO 33.

Com um unico MAX98357A, usar um alto-falante. Para dois alto-falantes, preferir dois amplificadores ou documentar claramente a limitacao. Nunca ligar SPK- ao GND se o modulo usar saida diferencial.

## Sensores Adicionais (Reservas Físicas)

| Sensor | ESP32 |
|---|---|
| Presence OUT | GPIO 27 |
| Radar OUT | GPIO 32 |
| Sound AO | GPIO 34 |

| Componente | Modulo | Alimentacao | Observacao |
|---|---|---|---|
| Presence OUT | Nenhum (reservado) | - | Sem sensor instalado. `PRESENCE_SENSOR_INSTALLED = false`: o GPIO 27 nao e lido e `presenceDetected` nao e publicado. |
| Radar OUT | RCWL-0516 | VIN 5 V | O pino `3V3` do modulo e saida do regulador dele; nao alimentar por ali. OUT 3.3 V direto no GPIO 32. Manter afastado da antena Wi-Fi do ESP32. |
| Sound AO | Nenhum (reservado) | 3V3 quando instalado | Sem sensor instalado (`SOUND_SENSOR_INSTALLED = false`). Se um for instalado: nunca alimentar em 5 V, AO acima de 3.3 V danifica o GPIO 34 (ADC1, somente entrada, sem pull interno). |

Deteccao de linha solta (ADR-0005): GPIO 32 (e o GPIO 27, se um PIR for instalado) e lido com pull-up e
depois pull-down internos. Se o nivel acompanha o resistor, a linha esta solta e
a leitura e descartada (`line_floating`). O GPIO 34 nao tem pull interno, entao
um sensor de som futuro ficaria como diagnostico serial com `connection=unverified`.

Regras eletricas:

- Nao alimentar alto-falante diretamente pelo ESP32.
- Nao ligar dois alto-falantes em paralelo sem validacao eletrica.
- Validar consumo de corrente do amplificador e do alto-falante.
- Registrar brownout, ruido, travamento ou reboot no evidence run.
- Adicionar capacitor ou mitigacao de fonte somente com evidencia.

## Regras de mudanca

Qualquer alteracao de pinagem deve atualizar `include/AppConfig.h`, este documento, o SDD, ADR aplicavel e gates de contrato.
