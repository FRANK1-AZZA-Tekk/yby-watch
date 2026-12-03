# YBY Watch — Core Firmware v0.1


## Ecossistema YBY

SEED executa local; Core orquestra stack/HITL; Watch é cliente fino;
YBY documenta o produto; o resto é arquivo.

| Tipo | Fonte canônica |
|---|---|
| Visão / roadmap macro | YBY |
| ADRs de fronteira (produto) | YBY/docs/adr/ |
| ADRs de stack / Compose / Mem0 | yby-core/docs/adr/ |
| Runtime / skills / voz / safety | yby-seed |
| Orquestração / HITL / integração | yby-core |
| Firmware | yby-watch |
| Benchmarks | yby-seed-local |
| Histórico | docs/historical/ do dono |
| Decisões runtime D1–D15 | yby-seed/DECISIONS.md |

Índices de ADRs (números iguais ≠ mesmo doc):
[produto](https://github.com/FRANK1-AZZA-Tekk/YBY/blob/main/docs/adr/README.md) ·
[stack](https://github.com/FRANK1-AZZA-Tekk/yby-core/blob/main/docs/adr/README.md).

Firmware ESP-IDF modular, seguro, eficiente e testável para o **LilyGO T-Watch S3 Plus LoRa (variante SX1262)**.

Este repositório contém exclusivamente o firmware do relógio. O cérebro do ecossistema YBY (memória, agentes, LLM, roteador de IA e ferramentas MCP) permanece em repositório separado (`yby-core`).

> **Estado atual (Fase P0.2 — Hardening, Design Before Flash e Preparação Completa):** firmware endurecido com Design System monocromático Nothing-inspired (11 telas, 7 padrões hápticos, BLE seguro, Safe Mode, telemetria estruturada e suites Unity por componente) pronto para o **primeiro flash em bancada**. Nenhum periférico é considerado validado em hardware real até captura de log físico e preenchimento de [`docs/bench-tests.md`](docs/bench-tests.md).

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

O relógio **não** compete com o PC, **não** executa ASR/LLM/TTS, **não** mantém microfone ou Wi-Fi permanentemente ativos e **mantém LoRa SX1262 e GNSS desligados por software no MVP**.

---

## Escopo do MVP (`YBY Watch Core v0.1`)

1. Boot determinístico com `[BOOT_INFO]` (versão, motivo do reset, contador persistente de resets em NVS, política de rádios, modo `NORMAL`/`SAFE_MODE`), diagnóstico de PSRAM (`[PSRAM_DIAG]`) e diagnóstico completo dos 10 periféricos (`[BOOT_DIAG]`: `OK`, `FAIL`, `UNAVAILABLE`, `DISABLED_BY_POLICY`).
2. **Safe Mode** por periférico: falhas em Display, BLE, IMU ou PMU não travam o relógio nem disparam Watchdog — o firmware degrada de forma controlada, vibra padrão de erro e mantém logs + wake por botão PWR.
3. **Telemetria estruturada** (`components/yby_telemetry`): logs padronizados `[YBY_METRIC]`, `[YBY_EVENT]` e `[YBY_ERROR]` para bateria, estado da FSM, BLE, gestos, fila offline, erros por componente, tempo de boot, tempo de sessão e tempo de tela ativa.
4. Display IPS ST7789V3 (240x240) com **LVGL 9** e **Design System YBY Nothing-inspired** ([`docs/design-system.md`](docs/design-system.md)):
   - Paleta estritamente monocromática + vermelho `#FF3B30` apenas para erro/crítico (`#000000`, `#FFFFFF`, `#8A8F98`, `#3A3F46`, `#1A1D21`, `#FF3B30`).
   - 3 camadas tipográficas: Display dot-matrix `5x7` leve (hora `HH:MM`, logo `YBY`, foco `MM:SS`), Body sans geométrica (`Montserrat 14/16`) e Metadata mono uppercase (`UNSCII 8`).
   - **11 telas obrigatórias** flat sem menus profundos: Boot, Home, Status, Notification, Confirmation, Error, Offline, Focus, Voice Overlay (contrato passivo, sem microfone/ASR), Safe Mode e Diagnostic.
5. Touch capacitivo FT6336U em barramento I2C dedicado (sem sleep irreversível).
6. PMU AXP2101 com leitura de bateria, limite seguro de carga (`<= 125 mA`) e desligamento explícito de LoRa (`ALDO4`) e GNSS (`BLDO1` + `DC3`).
7. IMU BMA423 com gesto de levantar pulso, virar pulso, duplo toque, detecção de inatividade/sono e limiares configuráveis em `main/yby_config.h`.
8. **7 padrões hápticos consistentes** no sequenciador hardware do DRV2605 (click curto, 2 pulsos curtos, 3 pulsos fortes, pulso longo suave, pulso longo forte, pulso descendente de foco e padrão de identidade YBY no boot).
9. Relógio de tempo real PCF8563.
10. Canal **BLE-first endurecido** (`YBY-Watch`, NimBLE GATT) com **LE Secure Connections**, **bonding persistente em NVS**, **Privacy/RPA**, **pareamento apenas por ação física com timeout (60 s)** e 6 características separadas (telemetria, notificação, diagnóstico, confirmação MCP explícita, sincronização de hora e drenagem offline).
11. Modo de diagnóstico serial seguro (`[YBY_TEST]`) controlável por BLE autenticado ou sequência do botão físico PWR.
12. Fila offline persistente em NVS com limite explícito e contador de descartes (sem perda silenciosa).
13. Modos operacionais da máquina de estados (`BODY`, `AWAKE`, `LINKED`, `OFFLINE`, `SLEEP`).

Fora do MVP v0.1: LoRa ativo, GNSS ativo, Wi-Fi permanente, gravação contínua de microfone, YBY VOICE, wake word, ASR, LLM, TTS e menus profundos.

---

## Hardware Suportado

| Item | Especificação |
|---|---|
| Placa | LilyGO T-Watch S3 Plus LoRa |
| Variante de rádio | Semtech SX1262 (sub-GHz, 433–923 MHz) — **desligado por política no MVP** |
| MCU | Espressif ESP32-S3 dual-core LX7 até 240 MHz |
| Memória | Flash 16 MB QSPI, PSRAM 8 MB (padrão QSPI; validar QSPI vs OCT no boot real) |
| Display | IPS 1,3", ST7789V3, 240 x 240, SPI |
| Touch | Capacitivo FT6336U (barramento I2C dedicado, sem pino RESET) |
| PMU | X-Powers AXP2101 |
| IMU | Bosch BMA423 |
| RTC | NXP PCF8563 |
| Háptico | TI DRV2605 (ERM) |
| Áudio | MAX98357A (I2S Class D, standby) + Microfone PDM SPM1423HM4H-B (**desligado no MVP**) |
| GNSS | u-blox MIA-M10Q ou LS550G — **desligado por política no MVP** |

Consulte [`docs/hardware-map.md`](docs/hardware-map.md) para o mapa oficial de pinos, endereços I2C, trilhos de energia, alertas críticos e guia PSRAM QSPI vs OCT.

---

## Como Compilar

Pré-requisitos:

- **ESP-IDF v5.4.1** com target `esp32s3` instalado.
- Python 3.10+ (para scripts de validação em `test/scripts/`).
- Acesso ao ESP Component Registry na primeira compilação para baixar as versões fixadas em `main/idf_component.yml` (`lvgl/lvgl == 9.6.0~1` e `espressif/esp_lvgl_port == 2.9.2`). *(Nota: o firmware compila com `CONFIG_ESPTOOLPY_FLASHMODE_QIO=y` em runtime enquanto `build/flash_args` usa `--flash_mode dio` para gravação segura do bootloader/tabela de partições.)*

```bash
# 1. Carregar ambiente ESP-IDF (Linux / macOS)
. "$IDF_PATH/export.sh"

# 2. Definir alvo ESP32-S3
idf.py set-target esp32s3

# 3. Compilar firmware
idf.py build
```

No Windows (ESP-IDF PowerShell / Command Prompt):

```powershell
# 1. Abrir "ESP-IDF 5.4 PowerShell" ou executar export.ps1
& "$env:IDF_PATH\export.ps1"

# 2. Definir alvo e compilar
idf.py set-target esp32s3
idf.py build
```

---

## Preparação Completa para Flash e Primeiro Boot (8 Passos)

> **Importante:** nunca presuma que a porta serial é `/dev/ttyACM0`. Identifique sempre a porta correta antes de gravar.

### Passo 1 — Conectar o T-Watch S3 Plus via USB-C

Use um **cabo USB-C de dados** (evite cabos somente de carga) diretamente em uma porta USB do computador.

### Passo 2 — Identificar a porta serial correta

Desconecte o cabo, liste as portas, conecte o relógio e liste novamente para confirmar a nova porta atribuída ao dispositivo Espressif USB JTAG/serial debug unit (`VID: 0x303A`, `PID: 0x1001`):

**Linux:**

```bash
ls -l /dev/serial/by-id/
# ou listar dispositivos ACM/USB:
ls -l /dev/ttyACM* /dev/ttyUSB* 2>/dev/null
# verificar kernel log da porta recem-conectada:
dmesg | tail -n 20
```

Se houver erro de permissão no Linux, garanta que seu usuário pertence ao grupo `dialout` (Ubuntu/Debian) ou `uucp` (Arch):

```bash
sudo usermod -aG dialout "$USER"
# faça logout/login apos adicionar o grupo
```

**macOS:**

```bash
ls /dev/cu.usbmodem* /dev/cu.usbserial* 2>/dev/null
# detalhe com identificador USB:
ioreg -p IOUSB -l -w 0 | grep -i -E "Espressif|USB JTAG|IOCalloutDevice"
```

Use sempre o caminho `/dev/cu.usbmodem...` (e não `/dev/tty.*`).

**Windows (PowerShell):**

```powershell
# Listar portas COM e descricoes:
Get-CimInstance Win32_SerialPort | Select-Object DeviceID, Description, PNPDeviceID
# Alternativa com pyserial (ja incluso no ambiente ESP-IDF):
python -m serial.tools.list_ports -v
```

Identifique a porta `COMx` associada a `USB JTAG/serial debug unit` ou `VID:PID=303A:1001`.

### Passo 3 — Entrar em Download Mode (se necessário)

Se a porta serial não aparecer ou o `esptool` falhar ao sincronizar (comum após deep sleep ou firmware travado):

1. Mantenha o cabo USB-C conectado.
2. Segure o botão **BOOT** (`GPIO0`) na lateral da carcaça.
3. Com **BOOT** pressionado, pressione e solte o botão **RST**.
4. Solte o botão **BOOT**.
5. Repita o Passo 2 para confirmar a porta `PORTA` (a numeração pode mudar em Download Mode).

### Passo 4 — Executar Flash

Substitua `<PORTA>` pela porta identificada no Passo 2:

**Linux / macOS:**

```bash
idf.py -p <PORTA> flash
```

**Windows (PowerShell):**

```powershell
idf.py -p COMx flash
```

Se você entrou manualmente em Download Mode (Passo 3), pressione o botão **RST** ao término da gravação para iniciar o firmware.

### Passo 5 — Executar Monitor Serial

**Linux / macOS:**

```bash
idf.py -p <PORTA> monitor
```

**Windows (PowerShell):**

```powershell
idf.py -p COMx monitor
```

Para encerrar o monitor serial, pressione `Ctrl+]`.

### Passo 6 — Capturar Log Completo de Boot

Capture desde o reset até a estabilização no estado `AWAKE`/`BODY` (aguarde ~10 segundos após o boot).

**Linux / macOS:**

```bash
idf.py -p <PORTA> monitor | tee boot.log
```

**Windows (PowerShell):**

```powershell
idf.py -p COMx monitor | Tee-Object -FilePath boot.log
```

Alternativa multiplataforma gravando diretamente com `idf.py` ou `pyserial`:

```bash
# No monitor interativo do ESP-IDF, pressione Ctrl+T seguido de Ctrl+L para ligar/desligar gravacao em arquivo de log.
```

### Passo 7 — Rodar o Parser de Diagnóstico de Boot

Execute o validador sobre o arquivo capturado:

```bash
python3 test/scripts/parse_boot_diag.py boot.log
```

O script valida os 10 periféricos de `[BOOT_DIAG]`, bloqueia `FAIL` nos periféricos obrigatórios, exige `DISABLED_BY_POLICY` em `LORA_SX1262`, `GNSS_M10Q` e `MIC_PDM`, imprime um resumo legível no terminal e salva o relatório estruturado em `test/results/boot-diag.json`.

No Windows (caso `python3` não esteja no `PATH`, use `python`):

```powershell
python test/scripts/parse_boot_diag.py boot.log
```

### Passo 8 — Registrar o Resultado em `docs/bench-tests.md`

1. Verifique também a linha `[PSRAM_DIAG]` no `boot.log` (ver seção de PSRAM em [`docs/hardware-map.md`](docs/hardware-map.md)).
2. Registre data, SHA do commit (`git rev-parse --short HEAD`), status de cada teste e evidências reais no checklist executável em [`docs/bench-tests.md`](docs/bench-tests.md).
3. Registre medições reais de corrente na tabela de [`docs/power-budget.md`](docs/power-budget.md).

---

## Comandos Físicos (Botão PWR), Safe Mode e Observabilidade

### Ações do Botão Físico PWR

| Sequência no Botão PWR | Ação |
|---|---|
| **1 clique curto** | Acorda a tela (`BODY`/`SLEEP` -> `AWAKE`) ou retorna a `BODY` quando acordado |
| **2 cliques curtos (`<= 1,2 s`)** | Abre janela de **pareamento BLE físico** por `60 s` (LE Secure Connections + Bonding + RPA) |
| **3 cliques curtos (`<= 1,5 s`)** | Executa bateria segura de diagnóstico serial (`[YBY_TEST]` nos 10 subsistemas) |

### Safe Mode (Recuperação Segura por Periférico)

| Falha Detectada | Comportamento Seguro |
|---|---|
| **Display ST7789** | Pula inicialização/renderização LVGL; mantém logs seriais, vibração de erro e wake por PWR |
| **BLE NimBLE** | Força modo `OFFLINE`; mantém fila local em NVS e diagnósticos locais |
| **IMU BMA423** | Desabilita detecção de gestos (`yby_sense`); mantém wake por botão físico PWR |
| **PMU AXP2101** | Bloqueia entrada em Deep Sleep, registra `[YBY_ERROR]` crítico e vibra padrão de erro |

### Formato de Telemetria Estruturada

```text
[YBY_METRIC] name=battery_pct value=72 unit=%
[YBY_METRIC] name=state value=AWAKE
[YBY_EVENT] type=gesture name=wrist_raise
[YBY_ERROR] component=ble code=TIMEOUT detail=idle_conn_timeout
```

---

## Como Testar

- **Testes unitários Python (scripts de bancada):**

```bash
python3 -m unittest discover -s test/scripts -v
```

- **Checklist de validação física (11 testes obrigatórios):** [`docs/bench-tests.md`](docs/bench-tests.md)
- **Calibração de gestos BMA423:** [`docs/gesture-calibration.md`](docs/gesture-calibration.md)
- **Orçamento e medição real de energia:** [`docs/power-budget.md`](docs/power-budget.md)

---

## Estrutura do Repositório

```text
yby-watch/
├─ .github/workflows/
│  └─ build.yml               # CI ESP-IDF v5.4.1 (esp32s3) + testes Python + artifact
├─ main/
│  ├─ CMakeLists.txt
│  ├─ idf_component.yml
│  ├─ yby_main.c
│  ├─ yby_config.h            # Políticas MVP, timeouts e limiares configuráveis de gestos
│  └─ yby_boot.c              # Sequência de boot, [PSRAM_DIAG] e [BOOT_DIAG]
├─ components/
│  ├─ yby_hal/                # Único acesso a GPIO, I2C, SPI, UART, I2S + diagnósticos
│  ├─ yby_telemetry/          # Telemetria estruturada ([YBY_METRIC], [YBY_EVENT], [YBY_ERROR])
│  ├─ yby_power/              # Política AXP2101, sleep, wake e telemetria de energia
│  ├─ yby_sense/              # Gestos BMA423 com debounce configurável (sem microfone)
│  ├─ yby_ui/                 # LVGL 9, HUD minimalista, notificações e confirmação MCP
│  ├─ yby_shell/              # FSM, Safe Mode, BLE endurecido (6 características) e diagnóstico serial
│  └─ yby_offline/            # Fila offline persistente em NVS, alarmes e sync BLE
├─ docs/
│  ├─ hardware-map.md         # Pinos, barramentos, AXP2101, alertas e guia PSRAM QSPI/OCT
│  ├─ bench-tests.md          # Checklist executável de validação física (11 testes)
│  ├─ gesture-calibration.md  # Procedimento de calibração de gestos BMA423
│  ├─ power-budget.md         # Tabela de medições reais e guia USB/PPK2/multímetro
│  ├─ release-notes.md        # Notas de release watch-v0.1.0-alpha e rollback
│  └─ roadmap.md              # Roadmap P0–P5
├─ test/
│  ├─ hardware/               # Casos Unity ESP-IDF para alvo físico
│  ├─ scripts/                # Parser de diagnóstico de boot + testes unitários Python
│  └─ results/                # Saída local boot-diag.json (ignorada pelo git)
├─ CHANGELOG.md
├─ partitions.csv
├─ sdkconfig.defaults
├─ CMakeLists.txt
├─ README.md
└─ .gitignore
```

---

## Documentação

- [Design System Nothing-Inspired, 11 Telas e Hápticos](docs/design-system.md)
- [Mapa de Hardware, Pinos e PSRAM](docs/hardware-map.md)
- [Checklist de Testes de Bancada](docs/bench-tests.md)
- [Calibração de Gestos BMA423](docs/gesture-calibration.md)
- [Orçamento e Medição de Energia](docs/power-budget.md)
- [Notas de Release (`watch-v0.1.0-alpha`)](docs/release-notes.md)
- [Changelog](CHANGELOG.md)
- [Roadmap P0–P5](docs/roadmap.md)
