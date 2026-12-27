#pragma once

#include <stdint.h>

constexpr const char *ROOM_SLUG = "bedroom";
constexpr const char *DEVICE_EXTERNAL_ID = "esp32-bedroom-01";

constexpr unsigned long PUBLISH_INTERVAL_MS = 5000;
constexpr uint16_t MQTT_PACKET_BUFFER_SIZE = 1024;
// Para uso real, prefira 30000 ms para reduzir tráfego e leituras
// desnecessárias.

// ---- Descoberta automatica do broker MQTT na sub-rede /24 (ADR-0007) ----
constexpr bool MQTT_BROKER_AUTO_DISCOVERY_ENABLED = true;
constexpr uint8_t MQTT_DISCOVERY_BATCH_SIZE = 6;
constexpr unsigned int MQTT_DISCOVERY_TCP_TIMEOUT_MS = 60;
constexpr unsigned int MQTT_DISCOVERY_HANDSHAKE_TIMEOUT_MS = 150;
constexpr unsigned long MQTT_DISCOVERY_RETRY_COOLDOWN_MS = 10000;

constexpr int HEARTBEAT_LED_PIN = 2;
constexpr unsigned long HEARTBEAT_INTERVAL_MS = 1000;

constexpr int DHT_PIN = 4;
constexpr int DHT_TYPE = 22;

constexpr int I2C_SDA_PIN = 21;
constexpr int I2C_SCL_PIN = 22;
constexpr uint8_t BH1750_I2C_ADDRESS = 0x23;
constexpr uint8_t SCD40_I2C_ADDRESS = 0x62;  // SCD40 (CO2) no mesmo barramento SDA 21 / SCL 22

constexpr bool AUDIO_PLAYBACK_ENABLED = true;
constexpr int AUDIO_I2S_BCLK_PIN = 26;
constexpr int AUDIO_I2S_LRC_PIN = 25;
constexpr int AUDIO_I2S_DIN_PIN = 33;
// GPIO 27 reservado para um PIR futuro (ex.: AM312). Nao ha sensor instalado:
// com PRESENCE_SENSOR_INSTALLED = false o pino nao e lido e presenceDetected nao entra no payload.
constexpr bool PRESENCE_SENSOR_INSTALLED = false;
constexpr int PRESENCE_SENSOR_PIN = 27;
constexpr int RADAR_MOTION_SENSOR_PIN = 32;  // RCWL-0516 (radar), saida digital 3.3 V, alimentar em VIN 5 V
// Amostragem do radar para presenca: bem abaixo dos ~2 s que o RCWL-0516 segura o pino.
constexpr unsigned long RADAR_SAMPLE_INTERVAL_MS = 200;
// GPIO 34 reservado para um sensor de som futuro (ADC1, alimentar em 3V3). Nao ha sensor instalado.
constexpr bool SOUND_SENSOR_INSTALLED = false;
constexpr int SOUND_SENSOR_PIN = 34;
constexpr unsigned int DIGITAL_LINE_PROBE_SETTLE_US = 100;
constexpr int SOUND_SAMPLE_COUNT = 100;
constexpr unsigned int SOUND_SAMPLE_INTERVAL_US = 500;
constexpr int AUDIO_DEFAULT_VOLUME = 60;
constexpr int AUDIO_MAX_VOLUME = 100;
constexpr unsigned long AUDIO_MAX_DURATION_MS = 30000;
constexpr int AUDIO_QUEUE_CAPACITY = 4;

// ---- Sons de notificacao locais (docs/sdd/notification-sounds-sdd.md) ----
// Volume proprio, independente do volume de musica/fala comandada.
constexpr int NOTIFY_VOLUME = 80;
// Janela de silencio noturno em minutos-do-dia UTC.
// 22:00-07:00 horario local Brasil (UTC-3) == 01:00-10:00 UTC.
constexpr int NOTIFY_QUIET_START_MIN_UTC = 60;
constexpr int NOTIFY_QUIET_END_MIN_UTC = 600;

// ---- Indicadores visuais (LEDs externos) ----
// LED vermelho GPIO 18 e LED verde GPIO 19, ambos com resistor em serie,
// polaridade convencional, acionamento em nivel HIGH.
constexpr int RED_LED_PIN = 18;
constexpr int GREEN_LED_PIN = 19;
// Janela para classificar falha de conectividade como "prolongada" (LED vermelho intermitente).
constexpr unsigned long CONNECTIVITY_PROLONGED_FAULT_MS = 30000;

// ---- Display OLED (I2C compartilhado com BH1750 + SCD40) ----
constexpr bool OLED_ENABLED = true;
constexpr uint8_t OLED_I2C_ADDRESS = 0x3C;
constexpr uint8_t OLED_I2C_ADDRESS_ALT = 0x3D;
// Controlador: o modulo NFP1315-157B usa painel SSD1315 (compativel com
// comandos SSD1306). Se a validacao fisica mostrar deslocamento de colunas,
// trocar para SH1106 aqui — decisao documentada no wiring.
constexpr bool OLED_CONTROLLER_SH1106 = false;
constexpr uint8_t OLED_CONTRAST = 120;  // contraste reduzido: mitigacao de burn-in
constexpr unsigned long DISPLAY_FACE_MS = 15000;
constexpr unsigned long DISPLAY_ENVIRONMENT_MS = 10000;
constexpr unsigned long DISPLAY_DIAGNOSTICS_MS = 5000;
constexpr unsigned long DISPLAY_ALERT_MS = 6000;
constexpr unsigned long DISPLAY_ANIMATION_FRAME_MS = 120;  // ~8 fps, leve para o barramento I2C
// "Movimento recente" para a expressao de atencao do rosto.
constexpr unsigned long FACE_ATTENTION_WINDOW_MS = 8000;

// Thresholds ambientais PROVISORIOS (decisao do dono do projeto em 2026-12-20,
// ate existir regra formal no backend). Referencia amplamente usada de qualidade
// de ar interior: CO2 acima de 1000 ppm indica ventilacao necessaria.
constexpr unsigned int CO2_ALERT_THRESHOLD_PPM = 1000;
constexpr float TEMP_ALERT_THRESHOLD_CELSIUS = 30.0f;
// Inatividade do radar alem da qual o rosto entra em repouso (dado real).
constexpr unsigned long FACE_REST_AFTER_MS = 600000;
