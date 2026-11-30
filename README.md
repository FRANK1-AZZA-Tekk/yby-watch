# YBY Watch — Core Firmware v0.1

Firmware ESP-IDF modular, seguro, eficiente e testável para o **LilyGO T-Watch S3 Plus LoRa (variante SX1262)**.

Este repositório contém exclusivamente o firmware do relógio. O cérebro do ecossistema YBY (memória, agentes, LLM, roteador de IA e ferramentas MCP) permanece em repositório separado (`yby-core`).

---

## Visão do YBY Watch

O **YBY Watch** é um nó corporal leve, confiável e **offline-first**:

- Acorda por gesto de pulso ou botão físico.
- Exibe HUD minimalista de alto contraste com status essencial.
- Fornece feedback tátil (háptico) e visual imediato.
- Conecta-se ao smartphone (**Xiaomi 12**) via **BLE-first** (NimBLE).
- Recebe notificações e exige confirmação explícita do usuário para ações sensíveis.
- Persiste eventos localmente em fila offline quando sem conexão e sincroniza ao reconectar.
- Retorna automaticamente ao modo corpo (`BODY`) e modos de baixo consumo (`SLEEP`).

O relógio **não** compete com o PC, **não** executa ASR/LLM/TTS, **não** mantém microfone ou Wi-Fi permanentemente ativos e **mantém o LoRa SX1262 desligado por software no MVP**.

---

## Escopo do MVP (`YBY Watch Core v0.1`)

1. Boot determinístico e diagnóstico completo de hardware (reportando `OK`, `FAIL`, `UNAVAILABLE` ou `DISABLED_BY_POLICY`).
2. Display IPS ST7789V3 (240x240) com **LVGL 9** e HUD básica:
   - Hora (RTC PCF8563)
   - Bateria (PMU AXP2101)
   - Status BLE
   - Status do sistema (estado da FSM)
   - Botão **Status** (alvo >= 44 px)
   - Botão **Silenciar** (alvo >= 44 px)
3. Touch capacitivo FT6336U em barramento I2C dedicado.
4. PMU AXP2101 com leitura de bateria, limite seguro de carga (`<= 125 mA`) e desligamento explícito de LoRa (`ALDO4`) e GNSS (`BLDO1` + `DC3`).
5. IMU BMA423 com gesto de levantar pulso, virar pulso, duplo toque, detecção de inatividade/sono e debounce configurável.
6. Vibração háptica via DRV2605.
7. Relógio de tempo real PCF8563.
8. Canal **BLE-first** (NimBLE GATT) para pareamento com Xiaomi 12, notificações, confirmações e telemetria básica.
9. Fila offline persistente em NVS com limite explícito e contador de descartes (sem perda silenciosa).
10. Modos operacionais da máquina de estados (`BODY`, `AWAKE`, `LINKED`, `OFFLINE`, `SLEEP`).

Fora do MVP v0.1: LoRa ativo, GNSS ativo, Wi-Fi permanente, gravação contínua de microfone, ASR, LLM, TTS e menus profundos.

---

## Hardware Suportado

| Item | Especificação |
|---|---|
| Placa | LilyGO T-Watch S3 Plus LoRa |
| Variante de rádio | Semtech SX1262 (sub-GHz, 433–923 MHz) — **desligado no MVP** |
| MCU | Espressif ESP32-S3 dual-core LX7 até 240 MHz |
| Memória | Flash 16 MB QSPI, PSRAM 8 MB (validar modo QSPI/OPI em bancada) |
| Display | IPS 1,3", ST7789V3, 240 x 240, SPI |
| Touch | Capacitivo FT6336U (barramento I2C dedicado, sem pino RESET) |
| PMU | X-Powers AXP2101 |
| IMU | Bosch BMA423 |
| RTC | NXP PCF8563 |
| Háptico | TI DRV2605 (ERM) |
| Áudio | MAX98357A (I2S Class D) + Microfone PDM SPM1423HM4H-B |
| GNSS | u-blox MIA-M10Q ou LS550G — **desligado no MVP** |

Consulte [`docs/hardware-map.md`](docs/hardware-map.md) para o mapa oficial de pinos, endereços I2C, trilhos de energia e alertas críticos.

---

## Como Compilar

Pré-requisitos:

- **ESP-IDF v5.3+** (testado com v5.4.1) com target `esp32s3`.
- Acesso ao ESP Component Registry na primeira configuração para baixar `lvgl/lvgl` (9.x) e `espressif/esp_lvgl_port`.

```bash
# 1. Carregar ambiente ESP-IDF
. $IDF_PATH/export.sh

# 2. Definir alvo ESP32-S3
idf.py set-target esp32s3

# 3. Compilar firmware
idf.py build
```

---

## Como Gravar (Flash)

Conecte o T-Watch S3 Plus via cabo USB-C de dados e identifique a porta serial (ex.: `/dev/ttyACM0` no Linux):

```bash
idf.py -p /dev/ttyACM0 flash monitor
```

### Entrada Manual em Download Mode

Se o USB-CDC não responder (por exemplo, após deep sleep ou firmware travado), use a sequência oficial da LilyGO:

1. Conecte o cabo USB-C.
2. Segure o botão **BOOT** (GPIO0) na lateral da carcaça.
3. Com **BOOT** pressionado, pressione e solte o botão **RST**.
4. Solte o botão **BOOT**.
5. Execute `idf.py -p /dev/ttyACM0 flash`.
6. Pressione **RST** ao final da gravação para iniciar o firmware.

---

## Como Testar

- **Testes de bancada no hardware real:** siga os procedimentos passo a passo em [`docs/bench-tests.md`](docs/bench-tests.md).
- **Orçamento de energia e medições:** registre as medições reais em [`docs/power-budget.md`](docs/power-budget.md) antes de qualquer otimização.
- **Inspeção automatizada de log de boot:**

```bash
python3 test/scripts/parse_boot_diag.py < boot.log
```

---

## Estrutura do Repositório

```text
yby-watch/
├─ main/
│  ├─ CMakeLists.txt
│  ├─ idf_component.yml
│  ├─ yby_main.c
│  ├─ yby_config.h
│  └─ yby_boot.c
├─ components/
│  ├─ yby_hal/       # Único acesso a GPIO, I2C, SPI, UART, I2S + diagnósticos
│  ├─ yby_power/     # Política de energia AXP2101, sleep, wake e consumo
│  ├─ yby_sense/     # Gestos BMA423 com debounce (sem acordar microfone)
│  ├─ yby_ui/        # LVGL 9, HUD simples, notificações e confirmações
│  ├─ yby_shell/     # FSM (BODY/AWAKE/LINKED/OFFLINE/SLEEP), filas e BLE-first
│  └─ yby_offline/   # Fila offline persistente em NVS, alarmes e sync BLE
├─ docs/
│  ├─ hardware-map.md
│  ├─ bench-tests.md
│  ├─ power-budget.md
│  └─ roadmap.md
├─ test/
│  ├─ hardware/      # Casos de teste Unity/ESP-IDF para hardware e componentes
│  └─ scripts/       # Utilitários de bancada (parser de diagnóstico serial)
├─ sdkconfig.defaults
├─ CMakeLists.txt
├─ README.md
└─ .gitignore
```

---

## Documentação

- [Mapa de Hardware e Pinos](docs/hardware-map.md)
- [Roteiro de Testes de Bancada](docs/bench-tests.md)
- [Orçamento de Energia e Política de Rádios](docs/power-budget.md)
- [Roadmap P0–P5](docs/roadmap.md)
