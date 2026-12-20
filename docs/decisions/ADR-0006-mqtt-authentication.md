# ADR-0006 - Autenticacao do firmware no broker MQTT

## Status

Proposed (2026-12-20; pedido do dono: "Vamos adicionar seguranca nas filas")

## Contexto

Desde o ADR-020 do repositorio `smart-home`, o Mosquitto local fica publicado na
LAN privada para o ESP32 alcanca-lo. O broker aceitava conexoes anonimas, entao
qualquer aparelho da rede domestica podia publicar leituras falsas no topico do
quarto ou comandos de audio para o dispositivo.

## Decisao

1. O firmware aceita usuario e senha MQTT opcionais em `include/Secrets.h`
   (`MQTT_USERNAME_VALUE` e `MQTT_PASSWORD_VALUE`), arquivo que ja fica fora do Git.
2. Sem os dois valores preenchidos, a conexao continua anonima. Valor parcial
   (so usuario ou so senha) tambem conta como anonimo, para nunca mandar
   credencial incompleta ao broker.
3. O usuario MQTT do dispositivo e o proprio `DEVICE_EXTERNAL_ID`
   (`esp32-bedroom-01`). A ACL do broker usa esse nome (`%u`) para restringir o
   dispositivo aos proprios topicos.
4. O log mostra apenas `auth=password username=<usuario>` ou `auth=anonymous`.
   A senha nunca e registrada na serial.

## Consequencias

- Contrato do payload inalterado (ADR-0002).
- Trocar a senha exige regravar o firmware, porque ela fica compilada.
- MQTT continua sem TLS: a senha trafega em texto claro na LAN. Aceito para a POC
  local; TLS fica como proximo endurecimento.

## Validacao

- Testes nativos: conexao anonima sem credenciais, conexao com credenciais e
  credencial incompleta tratada como anonima.
- Validacao fisica de autenticacao no broker real e registrada separadamente.
