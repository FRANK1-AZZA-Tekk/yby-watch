# Roteiro de Testes de Bancada — YBY Watch Core v0.1

Todos os testes abaixo devem ser executados no hardware físico **LilyGO T-Watch S3 Plus LoRa (SX1262)** antes de habilitar otimizações ou evoluir para a fase P1.

Registre os resultados observados (passou/falhou, valores reais e SHA do commit).

---

## Pré-requisitos de Bancada

- Cabo USB-C de dados conectado ao PC Linux/macOS/Windows.
- `idf.py` (ESP-IDF v5.3+) instalado e ativo no shell.
- Smartphone **Xiaomi 12** com app BLE de teste (ex.: nRF Connect) ou cliente YBY.
- Amperímetro USB de precisão ou Nordic Power Profiler Kit II (PPK2) em série com a bateria (para o Teste 9).

---

## Teste 1 — Boot e Diagnóstico de Hardware

**Objetivo:** confirmar boot limpo, ausência de resets por Watchdog/Brownout e relatório de diagnóstico dos 10 periféricos.

**Procedimento:**
1. Grave o firmware (`idf.py -p <PORTA> flash monitor`).
2. Capture o log completo desde o ROM bootloader até a entrada no estado `BODY`/`AWAKE`.
3. Opcionalmente valide o log com `python3 test/scripts/parse_boot_diag.py < boot.log`.

**Critérios de aprovação:**
- Boot sem `Guru Meditation`, sem `TG0WDT`/`TWDT` e sem `PSRAM init failed`.
- `I2C_NUM_0` detecta `0x34` (AXP2101), `0x19` (BMA423), `0x51` (PCF8563) e `0x5A` (DRV2605, após `BLDO2=ON`).
- `I2C_NUM_1` detecta `0x38` (FT6336U).
- Relatório de diagnóstico exibe:
  - `AXP2101`: `OK`
  - `ST7789V3`: `OK`
  - `FT6336U`: `OK`
  - `BMA423`: `OK`
  - `PCF8563`: `OK`
  - `DRV2605`: `OK`
  - `MAX98357A`: `OK` ou `DISABLED_BY_POLICY` (standby)
  - `MIC_PDM`: `DISABLED_BY_POLICY`
  - `GNSS`: `DISABLED_BY_POLICY` (`BLDO1=OFF`, `DC3=OFF`)
  - `LORA_SX1262`: `DISABLED_BY_POLICY` (`ALDO4=OFF`)

---

## Teste 2 — Display ST7789V3 + LVGL 9

**Objetivo:** validar orientação, contraste, taxa de atualização e elementos da HUD inicial.

**Procedimento:**
1. Observe a tela após o boot.
2. Verifique visualmente a presença de:
   - Hora (`HH:MM`)
   - Percentual/tensão de bateria
   - Indicador BLE (`BLE: ADV` / `BLE: LINKED` / `BLE: OFF`)
   - Status do sistema (`AWAKE` / `LINKED` / `OFFLINE` / `BODY`)
   - Botão **Status** (altura >= 44 px)
   - Botão **Silenciar** (altura >= 44 px)
3. Verifique controle de brilho do backlight (GPIO45 PWM) sem cintilação visível.

**Critérios de aprovação:**
- Imagem nítida 240x240, cores corretas (sem inversão RGB/BGR), alto contraste e sem artefatos de DMA/SPI.

---

## Teste 3 — Touch Capacitivo FT6336U

**Objetivo:** validar coordenadas, alinhamento com a HUD e ausência de travamento após escurecer/acender tela.

**Procedimento:**
1. Toque no botão **Status** e observe a atualização/cartão de telemetria e log serial.
2. Toque no botão **Silenciar** e confirme a alternância do modo silencioso na HUD e no log.
3. Deixe a tela entrar em modo `BODY` (backlight apagado) e acorde o relógio novamente; toque nos dois botões outra vez.

**Critérios de aprovação:**
- 100% dos toques reconhecidos dentro da área >= 44 px sem deslocamento de eixo X/Y.
- Touch continua respondendo normalmente após múltiplos ciclos `AWAKE -> BODY -> AWAKE` (comprova que FT6336U não entrou em sleep irrecuperável).

---

## Teste 4 — PMU AXP2101 e Bateria

**Objetivo:** validar leitura de bateria, limite de carga seguro e desligamento dos trilhos proibidos.

**Procedimento:**
1. Com cabo USB conectado, verifique no log de telemetria: `VBUS present = true`, `charging`, tensão da bateria (`mV`) e percentual (`%`).
2. Desconecte o USB (se com bateria carregada) e verifique transição para descarga.
3. Confirme nos registradores reportados pelo diagnóstico que:
   - `ALDO4` (LoRa) = `0` (OFF)
   - `BLDO1` (GNSS novo) = `0` (OFF)
   - `DC3` (GNSS antigo) = `0` (OFF)
   - Corrente de carga configurada <= `125 mA`.

**Critérios de aprovação:**
- Tensão de bateria plausível (`3300–4350 mV`), percentual coerente (`0–100%`), trilhos de LoRa e GNSS confirmadamente desligados.

---

## Teste 5 — IMU BMA423 e Gestos

**Objetivo:** validar detecção de levantar pulso, virar pulso, duplo toque, inatividade e debounce sem acionar microfone.

**Procedimento:**
1. Aguarde o relógio entrar em estado `BODY` (tela apagada).
2. Execute o movimento natural de **levantar o pulso** para olhar a hora.
3. Repita 10 vezes com pausas de 2 segundos; faça movimentos rápidos consecutivos (< 500 ms) para validar o debounce.
4. Teste **virar pulso** e **duplo toque** no relógio.
5. Deixe o relógio imóvel sobre a mesa pelo tempo configurado de inatividade.

**Critérios de aprovação:**
- Levantar pulso acorda de `BODY -> AWAKE` em >= 8/10 tentativas naturais.
- Debounce impede disparos duplicados dentro da janela configurada (`YBY_GESTURE_DEBOUNCE_MS`).
- Log confirma que nenhum gesto ativa o microfone PDM.
- Inatividade retorna o relógio automaticamente para `BODY` e depois `SLEEP`.

---

## Teste 6 — Vibração Háptica DRV2605

**Objetivo:** validar pulso háptico de confirmação e respeito ao modo silencioso.

**Procedimento:**
1. Em modo normal, toque no botão **Status** e verifique feedback tátil curto.
2. Envie uma notificação de teste via BLE e verifique pulso háptico distinto.
3. Ative **Silenciar** na HUD e repita a notificação de teste.

**Critérios de aprovação:**
- Vibração nítida em modo normal.
- Em modo silencioso, notificações não disparam vibração (ou respeitam estritamente a política silenciosa definida).

---

## Teste 7 — RTC PCF8563

**Objetivo:** validar contagem de tempo e persistência após reinicialização.

**Procedimento:**
1. Ajuste a data/hora (via BLE ou comando de teste).
2. Reinicie o ESP32-S3 pressionando o botão **RST**.
3. Leia a hora exibida na HUD e no log de boot.

**Critérios de aprovação:**
- Hora preservada após reset sem drift anormal (desvio < 2 s durante o ciclo de reset) e `CLKOUT` desabilitado.

---

## Teste 8 — BLE-first com Xiaomi 12

**Objetivo:** validar advertising, conexão, troca de notificações, confirmação de ação sensível e reconexão após perda de sinal.

**Procedimento:**
1. No Xiaomi 12, abra um scanner BLE (ex.: nRF Connect) e localize o dispositivo `YBY-Watch`.
2. Conecte e descubra o serviço GATT YBY (`0xYBY0` / UUID 128-bit definido em `yby_ble.c`).
3. Leia a característica de Telemetria (bateria, estado FSM, tamanho da fila offline).
4. Escreva uma notificação na característica de Notificações e confirme exibição na HUD + vibração.
5. Escreva um pedido de ação sensível (ex.: confirmação MCP) e valide que a HUD exibe 1 pergunta + 1 ação de confirmação e retorna `APPROVED` ou `REJECTED` somente após toque explícito do usuário.
6. Desconecte o BLE no Xiaomi 12, gere 3 eventos locais (ex.: gestos/status), verifique incremento da fila offline e reconecte o BLE.

**Critérios de aprovação:**
- Transições corretas `AWAKE -> LINKED -> OFFLINE -> LINKED`.
- Eventos gerados offline são preservados (inclusive após reboot) e drenados em ordem quando o BLE reconecta.

---

## Teste 9 — Medição de Consumo (Baseline Obrigatória)

**Objetivo:** medir corrente real em cada modo antes de qualquer otimização (Regra Crítica #16).

**Procedimento:**
1. Desconecte o cabo USB-C e alimente exclusivamente pela bateria com o PPK2/amperímetro em série.
2. Meça corrente média durante 60 segundos em cada modo:
   - `AWAKE` (tela ligada, brilho padrão, BLE advertising)
   - `LINKED` (tela ligada, BLE conectado ao Xiaomi 12)
   - `BODY` (tela apagada, BLE advertising lento / idle, IMU ativa)
   - `SLEEP` (light sleep com wake IMU + botão PWR)
   - `DEEP_SLEEP` (wake botão PWR / timer)
3. Registre os números medidos na tabela de baseline em `docs/power-budget.md`.

**Critérios de aprovação:**
- Todos os 5 modos medidos e documentados com data, tensão da bateria e SHA do firmware.
- Confirmação de que desligar LoRa (`ALDO4`) e GNSS (`BLDO1`/`DC3`) eliminou consumo residual de RF.
