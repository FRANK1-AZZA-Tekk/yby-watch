# Mapa de Hardware — LilyGO T-Watch S3 Plus LoRa (SX1262)

Toda decisão de pino, barramento, trilho de alimentação e endereço I2C do YBY Watch é documentada aqui antes de virar código em `components/yby_hal/include/yby_pins.h`.

**Fontes oficiais utilizadas:**
- Especificação oficial da tarefa YBY Watch.
- Documentação oficial LilyGO (`LilyGoLib/docs/hardware/lilygo-t-watch-s3-plus.md` e `LilyGoLib/src/LilyGoWatchS3.cpp`).

> **Regra crítica:** não inventar pinos e não alterar este mapa sem validação na documentação oficial **e** no hardware real em bancada.

---

## 1. Tabela Completa de Pinos

| Periférico | Sinal | GPIO | Barramento / Função | Estado no MVP v0.1 | Status de Validação |
|---|---|---:|---|---|---|
| I2C Geral (`I2C_NUM_0`) | SDA | 10 | I2C0 Master (400 kHz) | Ativo (compartilhado c/ mutex) | Confirmado doc oficial / Validar bancada |
| I2C Geral (`I2C_NUM_0`) | SCL | 11 | I2C0 Master (400 kHz) | Ativo (compartilhado c/ mutex) | Confirmado doc oficial / Validar bancada |
| Touch FT6336U | SDA | 39 | I2C1 Master dedicado | Ativo | Confirmado doc oficial / Validar bancada |
| Touch FT6336U | SCL | 40 | I2C1 Master dedicado | Ativo | Confirmado doc oficial / Validar bancada |
| Touch FT6336U | INT | 16 | Entrada IRQ (ativo BAIXO) | Ativo | Confirmado doc oficial / Validar bancada |
| Touch FT6336U | RESET | NC | Não conectado fisicamente | N/A (ver Alerta #1) | Confirmado doc oficial |
| RTC PCF8563 | SDA / SCL | 10 / 11 | Compartilhado `I2C_NUM_0` | Ativo | Confirmado doc oficial / Validar bancada |
| RTC PCF8563 | INT | 17 | Entrada IRQ alarme (ativo BAIXO) | Ativo | Confirmado doc oficial / Validar bancada |
| IMU BMA423 | SDA / SCL | 10 / 11 | Compartilhado `I2C_NUM_0` | Ativo | Confirmado doc oficial / Validar bancada |
| IMU BMA423 | INT1 | 14 | Entrada IRQ gestos / wake | Ativo | Confirmado doc oficial / Validar bancada |
| PMU AXP2101 | SDA / SCL | 10 / 11 | Compartilhado `I2C_NUM_0` | Ativo | Confirmado doc oficial / Validar bancada |
| PMU AXP2101 | INT | 21 | Entrada IRQ PMU / PWR (ativo BAIXO) | Ativo | Confirmado doc oficial / Validar bancada |
| Háptico DRV2605 | SDA / SCL | 10 / 11 | Compartilhado `I2C_NUM_0` | Ativo (habilitado via BLDO2) | Confirmado doc oficial / Validar bancada |
| Display ST7789V3 | CS | 12 | `SPI2_HOST` | Ativo | Confirmado doc oficial / Validar bancada |
| Display ST7789V3 | MOSI | 13 | `SPI2_HOST` | Ativo | Confirmado doc oficial / Validar bancada |
| Display ST7789V3 | MISO | NC | Não conectado (`-1`) | N/A | Confirmado doc oficial |
| Display ST7789V3 | SCK | 18 | `SPI2_HOST` | Ativo | Confirmado doc oficial / Validar bancada |
| Display ST7789V3 | DC | 38 | Saída Data/Command | Ativo | Confirmado doc oficial / Validar bancada |
| Display ST7789V3 | RESET | NC | Não conectado (`-1`, software reset) | N/A | Confirmado doc oficial |
| Display ST7789V3 | Backlight | 45 | LEDC PWM | Ativo | Confirmado doc oficial / Validar bancada |
| Áudio MAX98357A | BCLK | 48 | `I2S_NUM_0` STD TX | Standby / Diagnóstico no MVP | Confirmado doc oficial / Validar bancada |
| Áudio MAX98357A | WCLK (LRCLK) | 15 | `I2S_NUM_0` STD TX | Standby / Diagnóstico no MVP | Confirmado doc oficial / Validar bancada |
| Áudio MAX98357A | DOUT | 46 | `I2S_NUM_0` STD TX | Standby / Diagnóstico no MVP | Confirmado doc oficial / Validar bancada |
| Microfone PDM (SPM1423) | SCK (CLK) | 44 | PDM RX | **Desligado por política no MVP** | Confirmado doc oficial / Validar bancada |
| Microfone PDM (SPM1423) | DATA | 47 | PDM RX | **Desligado por política no MVP** | Confirmado doc oficial / Validar bancada |
| GNSS (MIA-M10Q / LS550G) | TX (ESP -> GNSS) | 42 | `UART_NUM_1` (38400 8N1) | **Desligado por política no MVP** | Confirmado doc oficial / Validar bancada |
| GNSS (MIA-M10Q / LS550G) | RX (GNSS -> ESP) | 41 | `UART_NUM_1` (38400 8N1) | **Desligado por política no MVP** | Confirmado doc oficial / Validar bancada |
| GNSS | PPS | NC | Não conectado | N/A | Confirmado doc oficial |
| LoRa SX1262 | SCK | 3 | SPI dedicado (não inicializado) | **Desligado (ALDO4=OFF, alta-Z)** | Confirmado doc oficial / Validar bancada |
| LoRa SX1262 | MISO | 4 | SPI dedicado (não inicializado) | **Desligado (ALDO4=OFF, alta-Z)** | Confirmado doc oficial / Validar bancada |
| LoRa SX1262 | MOSI | 1 | SPI dedicado (não inicializado) | **Desligado (ALDO4=OFF, alta-Z)** | Confirmado doc oficial / Validar bancada |
| LoRa SX1262 | CS | 5 | Chip Select | **Desligado (ALDO4=OFF, alta-Z)** | Confirmado doc oficial / Validar bancada |
| LoRa SX1262 | RESET | 8 | Reset | **Desligado (ALDO4=OFF, alta-Z)** | Confirmado doc oficial / Validar bancada |
| LoRa SX1262 | BUSY | 7 | Busy | **Desligado (ALDO4=OFF, alta-Z)** | Confirmado doc oficial / Validar bancada |
| LoRa SX1262 | IRQ (DIO1) | 9 | Interrupt | **Desligado (ALDO4=OFF, alta-Z)** | Confirmado doc oficial / Validar bancada |
| Botão BOOT / Custom | BOOT | 0 | Entrada / Download Mode | Reserva p/ boot e teste | Confirmado doc oficial / Validar bancada |
| Infravermelho (IR12-21C) | TX | 2 | Não usado no MVP | Desligado | Confirmado doc oficial |

---

## 2. Barramentos

| Barramento | Porta ESP-IDF | Pinos | Velocidade | Política de Concorrência |
|---|---|---|---|---|
| I2C Geral | `I2C_NUM_0` | SDA=10, SCL=11 | 400 kHz | Protegido por mutex exclusivo em `yby_hal_bus.c` com timeout limitado (`200 ms`). |
| I2C Touch | `I2C_NUM_1` | SDA=39, SCL=40 | 400 kHz | Exclusivo do FT6336U (protegido por mutex próprio). |
| SPI Display | `SPI2_HOST` | SCK=18, MOSI=13, CS=12, DC=38 | 40 MHz (até 80 MHz validado em bancada) | Exclusivo do `esp_lcd` ST7789V3. |
| SPI LoRa | Não inicializado | SCK=3, MISO=4, MOSI=1, CS=5 | — | Mantido em alta impedância no MVP (`ALDO4 = OFF`). |
| UART GNSS | Não inicializado | TX=42, RX=41 | 38400 8N1 (quando habilitado em fases futuras) | Pinos em estado seguro no MVP (`BLDO1 = OFF`, `DC3 = OFF`). |
| I2S Áudio | `I2S_NUM_0` | BCLK=48, WCLK=15, DOUT=46 | 16 kHz 16-bit (sob demanda) | Sem stream contínuo no MVP. |

---

## 3. Endereços I2C (7-bit)

| Dispositivo | Endereço 7-bit | Barramento | Observações |
|---|---:|---|---|
| BMA423 (IMU) | `0x19` | `I2C_NUM_0` | Chip ID esperado no registrador `0x00`: `0x13`. |
| AXP2101 (PMU) | `0x34` | `I2C_NUM_0` | Chip ID no registrador `0x03` (bits `[7:6]`/`[3:0]` conforme datasheet X-Powers). |
| FT6336U (Touch) | `0x38` | `I2C_NUM_1` | Vendor ID (`0xA8`) esperado `0x11`, Chip ID (`0xA3`) `0x64` ou família FT6x36. |
| PCF8563 (RTC) | `0x51` | `I2C_NUM_0` | Desabilitar `CLKOUT` (`0x0D = 0x00`) no boot para preservar bateria backup. |
| DRV2605 (Háptico) | `0x5A` | `I2C_NUM_0` | Requer `BLDO2` (3,3 V) ligado no AXP2101 para responder no barramento I2C. |

---

## 4. Mapa de Canais de Energia (AXP2101)

| Canal AXP2101 | Tensão | Periférico | Política no Boot (MVP v0.1) | Política em `SLEEP` |
|---|---:|---|---|---|
| `DC1` | 3,3 V | ESP32-S3 | **LIGADO (nunca desligar)** | Ligado (ESP32-S3 em sleep) |
| `DC2` | — | Não utilizado | Desligado | Desligado |
| `DC3` | 3,3 V | GNSS (revisão PCB antiga sem BOOT/RST na tampa) | **DESLIGADO** | **DESLIGADO** |
| `DC4` / `DC5` | — | Não utilizado | Desligado | Desligado |
| `ALDO1` | — | Não utilizado | Desligado | Desligado |
| `ALDO2` | 3,3 V | Backlight do Display | Ligado apenas com tela acesa | Desligado |
| `ALDO3` | 3,3 V | Display ST7789V3 + Touch FT6336U | Ligado em `AWAKE`/`LINKED`/`OFFLINE` | Desligar apenas com isolamento de pinos ou manter em sleep conforme wake |
| `ALDO4` | 3,3 V | **LoRa SX1262** | **DESLIGADO (Regra Crítica #4)** | **DESLIGADO** |
| `BLDO1` | 3,3 V | **GNSS (revisão PCB Plus com BOOT/RST na tampa)** | **DESLIGADO (política MVP)** | **DESLIGADO** |
| `BLDO2` | 3,3 V | **Habilitação (EN) DRV2605** | Ligado sob demanda / pronto p/ pulso háptico | Desligado |
| `DLDO1` / `DLDO2` / `CPUSLDO` | — | Não utilizados | Desligado | Desligado |
| `VBACKUP` | 3,3 V | Bateria botão do RTC PCF8563 | Habilitado (carga 3,3 V) | Mantido (ou desligado em deep sleep extremo) |

---

## 5. Alertas Críticos de Hardware

1. **Touch FT6336U sem pino RESET (`NC`):** colocar o FT6336U em modo sleep via registrador I2C torna o touch irrecuperável sem cortar e religar `ALDO3` (o que também reinicia o display) ou resetar o relógio. O driver `yby_hal_touch_ft6336` **bloqueia** envio de sleep isolado.
2. **Corrente máxima de carga no AXP2101 (`<= 125 mA`):** a documentação oficial da LilyGO recomenda estritamente manter a corrente de carga **abaixo de 130 mA** para não danificar a bateria LiPo interna. O driver configura:
   - Pré-carga: `50 mA`
   - Corrente constante: `125 mA`
   - Corrente de terminação: `25 mA`
   - Tensão alvo inicial conservadora: `4,2 V` (confirmar na etiqueta da bateria física se a célula instalada é LiPo padrão `4,2 V` ou HV `4,35 V` antes de alterar).
3. **Dois canais possíveis de GNSS (`BLDO1` e `DC3`):** dependendo da revisão da PCB do T-Watch S3 Plus, o módulo GNSS (MIA-M10Q ou LS550G) pode estar em `BLDO1` ou `DC3`. O `yby_power` desliga **ambos** no boot e em sleep.
4. **Prevenção de back-powering no LoRa SX1262:** com `ALDO4` desligado, nenhum dos pinos `GPIO1, 3, 4, 5, 7, 8, 9` pode ser mantido em nível lógico alto. Todos são configurados em estado resetado/alta impedância pelo `yby_hal_lora_sx1262`.
5. **Vazamento de corrente (~600 uA) no display em deep sleep:** desligar `ALDO2`/`ALDO3` com os pinos SPI/DC/BL dirigindo nível alto causa fuga pelos diodos de proteção. O shutdown do display deve sempre colocar o ST7789V3 em `SLPIN`, apagar PWM do backlight, desligar o rail e isolar os GPIOs.
6. **Polaridade de interrupção EXT1 no ESP32-S3:** `PMU_INT` (GPIO21) e `TP_INT` (GPIO16) são ativos em nível **BAIXO**, enquanto `BMA423 INT1` (GPIO14) vem ativo em **ALTO** por padrão. Para wake simultâneo via `EXT1 (ANY_LOW)` em sleep, o driver `yby_hal_imu_bma423` configura `INT1` como **ativo BAIXO (open-drain)** ou utiliza `EXT0` + `EXT1` separados conforme o modo.
7. **Modo da PSRAM (QSPI vs OPI):** a documentação oficial da T-Watch S3 Plus indica `Flash 16 MB QSPI` e `PSRAM 8 MB QSPI`, porém há relatos de unidades com PSRAM Octal (OPI). Validar no primeiro boot em bancada com `esptool flash_id` e log do bootloader antes de fechar a configuração de produção.

---

## 6. Status de Validação

| Item | Documentação Oficial | Bancada Real (Hardware Físico) |
|---|---|---|
| Mapa de pinos principal (I2C0, I2C1, SPI, I2S, UART, LoRa) | Validado | Pendente (executar `docs/bench-tests.md`) |
| Canais AXP2101 (`ALDO4=OFF`, `BLDO1/DC3=OFF`, carga `<=125 mA`) | Validado | Pendente medição com multímetro / PPK2 |
| Tensão máxima da célula LiPo (`4,2 V` vs `4,35 V`) | Divergência doc vs código | Pendente inspeção física da bateria |
| Tipo de PSRAM (`QSPI` vs `OPI`) | QSPI na doc oficial | Pendente `esptool` / boot log |
| Modelo exato do GNSS embarcado (`MIA-M10Q` vs `LS550G`) | Ambos possíveis | Pendente (fora do MVP) |
| Polaridade wake simultâneo IMU + PWR | Projetado em software | Pendente teste de wake real |

---

## 7. Diagnóstico e Configuração de PSRAM (`QSPI` vs `OCT`)

O firmware YBY Watch Core v0.1 **não altera automaticamente** o modo de PSRAM entre QSPI e OCT. O boot emite sempre uma linha estruturada `[PSRAM_DIAG]` para inspeção em bancada:

```text
I (320) yby_boot: [PSRAM_DIAG] enabled=yes mode=QSPI detected_bytes=8388608 (8.00 MB) free_bytes=... status=OK
```

### Quando usar `CONFIG_SPIRAM_MODE_QUAD` (QSPI — padrão atual)

- Unidades **LilyGO T-Watch S3 Plus** montadas com ESP32-S3-FN16 / PSRAM **Quad SPI** (configuração documentada oficialmente na tabela de especificações da T-Watch S3 Plus).
- Mantenha `CONFIG_SPIRAM_MODE_QUAD=y` sempre que o primeiro boot exibir `status=OK` e `detected_bytes=8388608` (8 MB).

### Quando usar `CONFIG_SPIRAM_MODE_OCT` (OPI / Octal)

- Unidades ou lotes cujo módulo ESP32-S3 utiliza PSRAM **Octal SPI (OPI 8 MB)** (comum em variantes ESP32-S3R8 / alguns lotes de placas S3).
- Somente altere para `CONFIG_SPIRAM_MODE_OCT=y` quando o boot real em bancada comprovar falha no modo QSPI **ou** quando o `esptool` confirmar chip com PSRAM Octal.

### Como interpretar erros de PSRAM

1. **Erro ainda no bootloader / `esp_psram`:** mensagens como `PSRAM ID read error`, `SPIRAM init failed`, `Quad PSRAM not supported` ou reinício contínuo antes de `app_main` indicam incompatibilidade entre o modo configurado (`QUAD` vs `OCT`) e o chip físico.
2. **Erro reportado pelo firmware (`[PSRAM_DIAG]`):**
   - `status=FAIL detected_bytes=0`: `CONFIG_SPIRAM=y` está ativo, mas a PSRAM não inicializou no modo configurado; o log inclui a sugestão de configuração alternativa no campo `hint=...`.
   - `status=DISABLED`: `CONFIG_SPIRAM` foi desabilitado acidentalmente em `sdkconfig`.
3. **Atenção a conflito de pinos em modo OCT:** PSRAM Octal consome GPIOs 33–37 no ESP32-S3. Nenhum pino do mapa YBY Watch usa GPIO33–37 (`docs/hardware-map.md` Seção 1), portanto `OCT` não conflita com display/touch/I2C/LoRa/GNSS, mas ainda assim exige validação completa de boot após a troca.

### Como validar uma alteração de modo PSRAM

1. Inspecione o chip via `esptool` (substitua `<PORTA>`):

```bash
python -m esptool --port <PORTA> flash_id
```

2. Se necessário alterar o modo em `sdkconfig.defaults`, troque manualmente **uma única linha**:
   - Para QSPI: `CONFIG_SPIRAM_MODE_QUAD=y` (e remova `CONFIG_SPIRAM_MODE_OCT=y`)
   - Para OCT: `CONFIG_SPIRAM_MODE_OCT=y` (e remova `CONFIG_SPIRAM_MODE_QUAD=y`)
3. Regere o `sdkconfig`, recompile e grave:

```bash
rm -f sdkconfig
idf.py set-target esp32s3
idf.py build
idf.py -p <PORTA> flash monitor | tee boot_psram.log
```

4. Confirme que `[PSRAM_DIAG]` exibe `status=OK`, `detected_bytes=8388608` (8.00 MB) e que `python3 test/scripts/parse_boot_diag.py boot_psram.log` retorna exit code `0`.
5. Registre o modo confirmado na Seção 6 deste arquivo e em `docs/bench-tests.md`.

