# Evidence Summary — MQTT LAN Broker Auto-Discovery (ADR-0007)

- **Run ID:** `20261220-2158-mqtt-lan-auto-discovery`
- **Date:** `2026-12-20`
- **Status:** `passed`

## Commands Executed

1. `platformio test -e native` -> `exit 0` (`181/181` test cases passed, including 10 new discovery/security unit tests in `test/test_native/test_mqtt_discovery.cpp`).
2. `platformio run -e esp32dev` -> `exit 0` (`RAM: 15.6%`, `Flash: 79.5%`).
3. `py -3 scripts/check_secrets.py` -> `exit 0` (`Secrets check passed.`).
4. `powershell -File scripts/quality/check-unreachable-unity-tests.ps1` -> `exit 0` (`UNITY_TEST_HARNESS_PASSED`, `183/183`).
5. `powershell -File scripts/quality/check-pin-collision.ps1` -> `exit 0` (`PIN_MAPPING_VALIDATED`).
6. `powershell -File scripts/quality/check-secrets.ps1` -> `exit 0` (`FIRMWARE_SECRETS_GATE_PASSED_WITH_WARNINGS`).
7. `esptool.py --chip esp32 --port COM3 --baud 115200 ... write_flash ...` -> `exit 0` (`Hash of data verified`).

## Physical Observation (LAN MQTT Auto-Discovery Only)

- Boot serial on `COM3` confirmed `[CONFIG] mqttHost=auto`, `[CONFIG] mqttAutoDiscovery=enabled`, Wi-Fi IP `192.168.1.2/24`, and `[MQTT_SCAN] status=started localIp=192.168.1.2 mask=255.255.255.0 port=1883`.
- Live `home-ai-mosquitto` (`192.168.1.4:1883`) logged anonymous `esp32-probe` (`disconnected: not authorised` -> valid MQTT 3.1.1 `CONNACK 0x05`, zero credentials sent during scan), followed ~3s later by authenticated connection `New client connected ... as esp32-bedroom-01 (u'esp32-bedroom-01')` and live telemetry on `home/bedroom/esp32-bedroom-01/environment`.

## Non-Claims & Risks

- Validates MQTT LAN `/24` broker discovery and reconnection only; does **not** claim audio `play_audio_url` physical validation or production readiness.
- Without TLS (ADR-0006), active LAN impersonation while the real broker is offline remains an inherent non-TLS boundary documented in ADR-0007.
