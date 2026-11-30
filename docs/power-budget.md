# Orçamento de Energia — YBY Watch Core v0.1

> **Regra Crítica #16:** meça consumo real em bancada antes de otimizar. Os números iniciais abaixo separam claramente **referência do fabricante (LilyGO)**, **metas de projeto** e **medições reais a preencher**.

---

## 1. Parâmetros da Bateria (T-Watch S3 Plus)

- **Tensão nominal:** 3,7 V
- **Capacidade nominal (doc oficial LilyGO):** 1500 mAh (`5,55 Wh`) *(nota: `LilyGoWatchS3.cpp` calibra gauge em 940 mAh em alguns lotes — validar capacidade real impressa na célula em bancada)*.
- **Corrente máxima segura de carga (AXP2101):** `<= 125 mA` (aviso oficial LilyGO: manter abaixo de 130 mA).

---

## 2. Consumo por Modo

| Modo YBY Watch | Estado dos Subsistemas | Referência Hardware / Estimativa Inicial | Meta MVP v0.1 | Medição Real (Bancada) |
|---|---|---|---|---|
| `AWAKE` | CPU ativa, Display ST7789V3 ligado (PWM 60%), Touch ativo, IMU ativa, BLE advertising | ~70–120 mA (estimativa típica ESP32-S3 + IPS) | <= 100 mA média | `[A MEDIR]` |
| `LINKED` | Tela ligada + conexão BLE ativa (Xiaomi 12) | ~75–130 mA (estimativa) | <= 110 mA média | `[A MEDIR]` |
| `OFFLINE` | Tela ligada temporariamente + gravação NVS, sem rádio TX contínuo | ~65–110 mA (estimativa) | <= 100 mA média | `[A MEDIR]` |
| `BODY` | Tela apagada (`ALDO2=OFF`), IMU BMA423 monitorando gesto, BLE advertising lento / light sleep automático | ~2,4–8 mA (ref. LilyGO light sleep c/ touch: `2,38 mA`) | <= 5 mA média | `[A MEDIR]` |
| `SLEEP` (Light Sleep) | ESP32-S3 Light Sleep, display/BL off, wake por IMU (`GPIO14`) + PWR (`GPIO21`) | ~2,38 mA (ref. LilyGO) | <= 3 mA média | `[A MEDIR]` |
| `SLEEP` (Deep Sleep) | ESP32-S3 Deep Sleep, `ALDO2/3/4/BLDO1/2/DC3 = OFF`, wake por PWR/timer | `460–530 uA` (ref. LilyGO) | <= 600 uA | `[A MEDIR]` |
| Power OFF | Apenas domínio backup RTC (`VBACKUP`) | `50 uA` (ref. LilyGO) | <= 60 uA | `[A MEDIR]` |

---

## 3. Metas de Bateria (Perfil de Uso Diário Típico)

Perfil de referência de um dia (24 h):
- 60 interações curtas/dia de 15 s em `AWAKE`/`LINKED` (~15 min/dia de tela ativa).
- ~15 h45 em modo `BODY` (pulso ativo, tela apagada, BLE em baixo duty-cycle).
- ~8 h em modo `SLEEP` (sono / inatividade prolongada).

Metas:
- **Baseline MVP v0.1 (P0):** >= 24 horas contínuas sem recarga (com bateria 940–1500 mAh e sem LoRa/GNSS/Wi-Fi).
- **Meta P1 (YBY Reflex):** >= 48 horas com ajuste fino de intervalo de advertising BLE e brilho adaptativo.
- **Meta P2 (YBY Link):** >= 36–48 horas com conexão BLE persistente otimizada (`slave latency` + `conn interval` negociados com Xiaomi 12).

---

## 4. Política de Rádios

| Rádio / Sensor RF | Política no MVP v0.1 | Controle de Hardware / Software |
|---|---|---|
| **BLE (NimBLE)** | **Canal principal (BLE-first)** | Ativo em `AWAKE`, `LINKED` e advertising de baixo duty-cycle em `BODY`; desligado em deep sleep. |
| **LoRa SX1262** | **DESLIGADO permanentemente** | `AXP2101 ALDO4 = OFF` no boot; pinos `GPIO1,3,4,5,7,8,9` em alta impedância; sem driver SPI carregado. |
| **GNSS (MIA-M10Q / LS550G)** | **DESLIGADO permanentemente** | `AXP2101 BLDO1 = OFF` **e** `DC3 = OFF` no boot; UART não inicializada. |
| **Wi-Fi** | **DESLIGADO permanentemente** | Não inicializado no MVP (`YBY_WIFI_ENABLED = 0`); proibido Wi-Fi permanente. |
| **Microfone PDM** | **DESLIGADO continuamente** | Sem captura contínua no MVP (`YBY_MIC_CONTINUOUS = 0`); gestos nunca acordam microfone. |

---

## 5. Política de Light Sleep e Deep Sleep

1. **Inatividade curta (`AWAKE`/`LINKED`/`OFFLINE` -> `BODY`):**
   - Após `YBY_SCREEN_TIMEOUT_MS` (padrão `15 s`) sem toque nem notificação ativa, o sistema reduz brilho para 0, envia `DISPOFF`/`SLPIN` ao ST7789V3, desliga `ALDO2` (backlight) e entra em `BODY`.
   - O FT6336U **não** recebe comando I2C de sleep (pois não possui pino RESET conectado).
2. **Inatividade prolongada ou sono (`BODY` -> `SLEEP`):**
   - Após `YBY_SLEEP_TIMEOUT_MS` (padrão `10 min`) sem movimento detectado pelo BMA423 (ou evento de sono), `yby_power` entra em Light Sleep (ou Deep Sleep se configurado), mantendo wake por `BMA423 INT1` (GPIO14) e `AXP2101 PMU_INT` (GPIO21 / botão PWR).
   - Antes de Deep Sleep: salva a fila offline em NVS (`yby_offline_flush_nvs`), desliga `ALDO2`, `ALDO3`, `ALDO4`, `BLDO1`, `BLDO2`, `DC3`, isola pinos SPI/I2C/LoRa/GNSS em estado seguro para evitar fuga de ~600 uA e configura fontes de wake.
3. **Registro de consumo por modo:**
   - O componente `yby_power` contabiliza o tempo acumulado (`ms`) em cada modo (`BODY`, `AWAKE`, `LINKED`, `OFFLINE`, `SLEEP`) e estima o consumo com base na tabela calibrada em bancada, expondo isso na telemetria básica.
