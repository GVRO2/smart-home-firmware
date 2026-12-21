# ADR-0007 - Descoberta automatica do broker MQTT na sub-rede LAN

## Status

Proposed (2026-12-20; pedido do dono: "faz um codigo que faz um scan nas portas e se conecta")

## Contexto

O host local que executa o container `home-ai-mosquitto` recebe IPv4 via DHCP na
LAN domestica (`192.168.1.0/24`) e trocou de endereco varias vezes no mesmo dia
(`.3` -> `.2` -> `.4`). Como `MQTT_HOST_VALUE` ficava compilado como IP literal em
`include/Secrets.h`, cada renovacao de lease DHCP desconectava o ESP32 ate editar
`Secrets.h` e regravar a placa manualmente. A resolucao via mDNS do Windows
(`<hostname>.local`) tambem se mostrou ambigua na estacao de desenvolvimento por
expor interfaces virtuais (Radmin VPN, WSL e Hyper-V) junto com a interface LAN.

## Decisao

1. `AppConfig.h` habilita `MQTT_BROKER_AUTO_DISCOVERY_ENABLED = true` com
   varredura incremental em lotes (`MQTT_DISCOVERY_BATCH_SIZE = 6`,
   `MQTT_DISCOVERY_TCP_TIMEOUT_MS = 60`,
   `MQTT_DISCOVERY_HANDSHAKE_TIMEOUT_MS = 150`,
   `MQTT_DISCOVERY_RETRY_COOLDOWN_MS = 10000`).
2. `MQTT_HOST_VALUE` em `include/Secrets.h` pode ser tanto um IPv4 privado
   explicito (com fallback automatico quando esse IP deixa de responder) quanto
   `"auto"` (ou `"auto-lan"`).
3. Ordem de tentativa quando desconectado e com Wi-Fi ativo:
   - host configurado em `MQTT_HOST_VALUE` (exceto quando `"auto"`/`""`);
   - ultimo IP valido salvo em NVS (`Preferences`, namespace `mqtt-disc`), desde
     que pertenca a mesma sub-rede privada `/24`..`/30` atual;
   - varredura incremental nao bloqueante da sub-rede local (`1..254` em `/24`,
     ignorando o proprio IP do ESP32) na porta `MQTT_PORT_VALUE` (`1883`),
     executando um lote curto por iteracao do `loop()` para nao congelar OLED,
     LEDs, sensores ou audio.
4. Protecao das credenciais MQTT durante o scan:
   - a varredura **nunca** envia `MQTT_USERNAME_VALUE` nem `MQTT_PASSWORD_VALUE`;
   - cada porta TCP aberta recebe apenas um pacote `MQTT 3.1.1 CONNECT` anonimo
     (`flags = 0x02`, `clientId = "esp32-probe"`) e precisa responder com um
     `CONNACK` MQTT 3.1.1 valido (`0x20 0x02 <ackFlags> <0x00..0x05>`, como
     `20 02 00 05` do Mosquitto com `allow_anonymous false`);
   - **fail-closed em ambiguidade**: se mais de um IP da sub-rede responder como
     broker MQTT valido, a descoberta aborta (`ambiguous_multiple_brokers`) sem
     enviar credenciais para nenhum candidato;
   - o novo IP so e gravado na NVS apos o `CONNECT` autenticado ter sucesso.

## Consequencias

- Mudancas de IP DHCP do PC na mesma sub-rede `/24` sao absorvidas
  automaticamente em ~2-3 segundos sem regravar o firmware, e nos boots seguintes
  a reconexao ocorre direto via cache NVS.
- Portas TCP nao-MQTT abertas na LAN sao ignoradas sem receber credenciais, e a
  presenca de um segundo broker na mesma `/24` bloqueia o envio da senha.
- Limite honesto de seguranca: enquanto o MQTT operar sem TLS (ADR-0006), um
  atacante ativo na mesma LAN Wi-Fi ainda poderia personificar o broker caso o
  broker real estivesse desligado (unico respondedor falso de `CONNACK 0x05`).
  Em redes nao confiaveis, recomenda-se desativar
  `MQTT_BROKER_AUTO_DISCOVERY_ENABLED` e migrar para TLS com validacao de
  certificado do servidor.
