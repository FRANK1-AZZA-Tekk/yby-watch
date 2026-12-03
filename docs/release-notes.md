# Release Notes — `watch-v0.1.0-alpha`

- **Versão / Tag alvo:** `watch-v0.1.0-alpha`
- **Hardware alvo:** LilyGO T-Watch S3 Plus LoRa SX1262 (ESP32-S3, 16 MB Flash, 8 MB PSRAM)
- **Toolchain:** ESP-IDF `v5.4.1`, FreeRTOS, LVGL `9.x`, NimBLE
- **Status de validação física:** **PENDENTE — compilado e validado em build/testes estáticos; aguardando primeiro flash e captura de log em hardware físico.**

> Esta release prepara a base estável do **YBY Watch Core v0.1** para o primeiro flash em bancada, execução dos 11 testes físicos em `docs/bench-tests.md`, calibração real de gestos e medição real de consumo. **Não** inclui YBY VOICE, ASR, LLM, TTS, Wi-Fi, LoRa ou GNSS.

---

## 1. Instruções de Flash

> Não presuma que a porta serial é `/dev/ttyACM0`. Identifique a porta no seu sistema conforme `README.md` (Linux: `/dev/ttyACM*` ou `/dev/ttyUSB*`; macOS: `/dev/cu.usbmodem*`; Windows: `COMx`).

### Opção A — Compilando a partir do código-fonte (ESP-IDF v5.4.1)

```bash
git clone https://github.com/FRANK1-AZZA-Tekk/yby-watch.git
cd yby-watch
git checkout watch-v0.1.0-alpha
idf.py set-target esp32s3
idf.py build
idf.py -p <PORTA_SERIAL> flash monitor
```

### Opção B — Usando os binários pré-compilados do artifact de CI

Baixe o artifact `yby-watch-esp32s3-*` do GitHub Actions (`bootloader/bootloader.bin`, `partition_table/partition-table.bin`, `yby-watch.bin`, `flash_args`, `build-manifest.json`, `SHA256SUMS.txt`).

Primeiro, valide a integridade criptográfica dos binários antes de gravar ou fazer rollback:

```bash
sha256sum -c SHA256SUMS.txt
```

Em seguida, grave o firmware usando os mesmos caminhos relativos do `flash_args`:

```bash
python3 -m esptool --chip esp32s3 -p <PORTA_SERIAL> -b 460800 \
  --before default_reset --after hard_reset write_flash \
  --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x0 bootloader/bootloader.bin \
  0x8000 partition_table/partition-table.bin \
  0x30000 yby-watch.bin
```

*(O offset `0x30000` corresponde à partição `factory` definida em `partitions.csv`. Como o layout do artifact espelha exatamente `flash_args`, você também pode executar diretamente no diretório extraído: `python3 -m esptool --chip esp32s3 -p <PORTA_SERIAL> -b 460800 write_flash "@flash_args"`.)*

> **Bundle de Debug (`yby-watch-debug-*`):** o CI também publica um artifact separado contendo `yby-watch.elf`, `yby-watch.map` e `sdkconfig`. Guarde-o junto ao firmware testado para decodificar backtraces (`xtensa-esp32s3-elf-addr2line -pfiaC -e yby-watch.elf <ENDERECO>`) caso ocorra algum panic em bancada.

Se o relógio não entrar em modo download automaticamente:
1. Conecte o cabo USB-C de dados.
2. Segure o botão `BOOT` (GPIO0) ou `PWR` conforme revisão da placa.
3. Pressione e solte `RESET` (se acessível) ou reconecte o cabo mantendo `BOOT` pressionado por 2 segundos.
4. Solte e execute o comando de flash.

### Validação imediata pós-flash

Capture os 20 primeiros segundos do boot serial em `boot.log` e execute:

```bash
python3 test/scripts/parse_boot_diag.py boot.log
```

Resultado esperado: **PASS** (exit code `0`) e relatório gravado em `test/results/boot-diag.json`.

---

## 2. Instruções de Rollback

### 2.1 Backup preventivo (recomendado antes do primeiro flash)

Antes de gravar o YBY Watch pela primeira vez, recomenda-se salvar a flash original de fábrica:

```bash
python3 -m esptool --chip esp32s3 -p <PORTA_SERIAL> -b 460800 read_flash 0x0 0x1000000 backup-twatch-factory.bin
```

### 2.2 Restaurar firmware anterior ou imagem de fábrica

Para voltar integralmente ao backup de fábrica:

```bash
python3 -m esptool --chip esp32s3 -p <PORTA_SERIAL> -b 460800 write_flash 0x0 backup-twatch-factory.bin
```

Para reverter apenas para um build/tag anterior do YBY Watch:

```bash
git checkout <TAG_OU_COMMIT_ANTERIOR>
idf.py fullclean
idf.py set-target esp32s3
idf.py -p <PORTA_SERIAL> flash
```

Caso queira limpar dados persistidos na partição NVS (ex.: fila offline corrompida durante testes):

```bash
idf.py -p <PORTA_SERIAL> erase-flash
idf.py -p <PORTA_SERIAL> flash
```

---

## 3. Status de Periféricos

| Periférico | Chip | Política v0.1 | Implementação Firmware | Validação Física em Hardware |
|---|---|---|---|---|
| PMU / Bateria | AXP2101 | Obrigatório (`OK`) | Implementado (`yby_hal`) | **Pendente** (aguardando bancada) |
| Display | ST7789V3 | Obrigatório (`OK`) | Implementado (`yby_hal` + LVGL 9) | **Pendente** (aguardando bancada) |
| Touch | FT6336U | Obrigatório (`OK`) | Implementado (`yby_hal` + LVGL indev) | **Pendente** (aguardando bancada) |
| IMU / Gestos | BMA423 | Obrigatório (`OK`) | Implementado (`yby_hal` + `yby_sense`) | **Pendente** (aguardando bancada) |
| RTC | PCF8563 | Obrigatório (`OK`) | Implementado (`yby_hal`) | **Pendente** (aguardando bancada) |
| Háptico | DRV2605L | Obrigatório (`OK`) | Implementado (`yby_hal`) | **Pendente** (aguardando bancada) |
| Áudio TX | MAX98357A | Standby / Reservado (`OK`/`STANDBY`) | Pino/standby controlado (`yby_hal`) | **Pendente** (aguardando bancada) |
| BLE | ESP32-S3 NimBLE | Canal principal (LE SC, bonding NVS, RPA, pareamento físico 60 s, GATT ENC) | Implementado (`yby_ble`) | **Pendente** (aguardando Xiaomi 12) |
| LoRa | SX1262 | `DISABLED_BY_POLICY` | Rail `ALDO4=OFF`, pinos Hi-Z | **Pendente** (verificar no log) |
| GNSS | MIA-M10Q | `DISABLED_BY_POLICY` | Rails `BLDO1/DC3=OFF`, UART off | **Pendente** (verificar no log) |
| Microfone | PDM | `DISABLED_BY_POLICY` | Desligado continuamente | **Pendente** (verificar no log) |
| Wi-Fi | ESP32-S3 Wi-Fi | `DISABLED_BY_POLICY` | Não compilado/não inicializado (`esp_wifi_init` ausente) | Validado estaticamente (`.map`) |

---

## 4. Limitações Conhecidas

1. **Validação física ainda não executada:** nenhum periférico foi testado fisicamente em bancada até o momento desta preparação; os checklists de `docs/bench-tests.md` e a tabela de `docs/power-budget.md` permanecem intencionalmente em branco.
2. **Modo PSRAM (QSPI vs OCT):** o firmware vem configurado por padrão em `CONFIG_SPIRAM_MODE_QUAD=y` (`QSPI`). Unidades T-Watch S3 Plus com chip PSRAM Octal exigem alteração manual via `idf.py menuconfig` conforme instrução emitida no log `[PSRAM_DIAG]` e em `docs/hardware-map.md`.
3. **Limiares de gestos não calibrados no pulso:** os valores em `main/yby_config.h` são iniciais e precisam de calibração em hardware real seguindo `docs/gesture-calibration.md`.
4. **Consumo real não medido:** ainda não há medições de corrente via PPK2, multímetro ou medidor USB; nenhuma estimativa substitui a medição real em `docs/power-budget.md`.
5. **Escopo restrito ao Core v0.1:** YBY VOICE, ASR, LLM, TTS, Wi-Fi, microfone contínuo, GNSS e LoRa estão deliberadamente fora desta release.
6. **Pareamento BLE físico obrigatório (P0.2):** todas as 6 características GATT exigem link criptografado (LE Secure Connections + bonding em NVS + RPA). Para parear um novo telefone (ex.: Xiaomi 12), execute **2 cliques curtos no botão físico PWR** para abrir a janela de pareamento de `60 s` e confirme o PIN exibido no relógio. Ações sensíveis MCP continuam bloqueadas até aprovação explícita do usuário.
7. **Safe Mode e Observabilidade (P0.2):** falhas de Display, BLE, IMU ou PMU colocam o firmware em `boot_mode=SAFE_MODE` com degradação controlada sem travar o watchdog, exibem a tela `Safe Mode` (quando o display está operacional) e registram telemetria estruturada (`[YBY_METRIC]`, `[YBY_EVENT]`, `[YBY_ERROR]`, `[BOOT_INFO]`) no serial.
8. **Design System Nothing-Inspired e Voice Overlay Passivo (P0.2):** todas as 11 telas seguem a paleta estrita monocromática + vermelho `#FF3B30` (`docs/design-system.md`) e os 7 padrões hápticos do sequenciador DRV2605. A tela `Voice Overlay` é estritamente um contrato visual passivo na v0.1 — microfone, ASR, LLM e TTS permanecem desabilitados.
9. **Hardening de Energia, Segurança, Memória (Camada 1) e QA/CI Pré-Flash:**
   - **Memória IRAM/DIRAM (Camada 1 conservadora, sem Camada 2):** `.iram0.text = 89.387 B` (`<= 90.000 B`), IRAM efetiva total `= 90.414 B` (`<= 91.384 B`), `DIRAM .text = 74.031 B` (`<= 75.000 B`), `DIRAM total = 175.615 B` (`51,39%`, `166.145 B` livres) e `yby-watch.bin = 1.016.768 B` (`75%` livres na partição `factory`). SPI Master ISR, heap/tlsf, PMU ISR, vetores Xtensa, SPI Flash, cache, PSRAM, controlador BLE crítico, PHY, wake/sleep/clock e WDT/panic mantidos em IRAM.
   - **Energia:** display `ST7789V3` em `SLPIN + DISPOFF` e touch `FT6336U` pausado (`lv_indev_enable(..., false)`) em `BODY`/`SLEEP`, `yby_sense` reduzido para `100 ms` em `SLEEP`, `yby_power` com ISR de PMU em IRAM (`pmu_irq_isr_notify`) + histerese de bateria baixa (`<= 15%` dispara / `>= 20%` rearma), parada de BLE antes de sleep (`yby_ble_stop_for_sleep`), wake EXT1 em Light Sleep (`PWR` + `BMA423 INT`) e Deep Sleep bloqueado em PMU Safe Mode com isolamento de pinos (`yby_hal_isolate_pins_for_deep_sleep`).
   - **Segurança BLE:** LE Secure Connections (`SC_ONLY=1`, `MITM=1`, chave `>= 128 bits`), bonding NVS, RPA estrito (sem fallback para MAC estático e ocultação de nome quando pareado), desconexão automática de peers não autenticados em `10 s`, janela de pareamento físico por 2 cliques em `PWR` (`60 s`, bloqueio após 3 falhas, PIN efêmero `REDACTED` em logs), trava de concorrência em confirmação MCP (`is_confirm_busy`, timeout `30 s`, sem enfileirar `APPROVED` offline), validação estrita de data/hora ISO e escape JSON seguro (`yby_ble_json_escape`).
   - **Qualidade/CI:** todas as 8 suítes Unity (7 componentes + 1 hardware) compiladas com `-Wall -Werror` no CI, runner C puro no host com ASan/UBSan (93 asserções), 16 testes Python (`parse_boot_diag.py` + `check_release_consistency.py`), gate de política (`check_policy_gates.py` travando Camada 1 e bloqueando Camada 2), gate de 3 tetos IRAM/DIRAM, staging `release-bundle/` fora de `build/` com `SHA256SUMS.txt` + `build-manifest.json` e bundle de debug (`.elf`/`.map`/`sdkconfig`).
