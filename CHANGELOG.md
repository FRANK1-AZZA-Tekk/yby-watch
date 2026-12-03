# Changelog

Todas as mudanças relevantes do **YBY Watch Core** são registradas neste arquivo.

Formato baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/).

---

## [watch-v0.1.0-alpha] — Hardening P0.2 + Preparação P0.1 (Validação Física Pendente)

### Adicionado

- **Design System Nothing-Inspired e 11 Telas Obrigatórias (`components/yby_ui` + `docs/design-system.md`):**
  - Paleta estritamente monocromática + vermelho exclusivo para erro/crítico (`#000000`, `#FFFFFF`, `#8A8F98`, `#3A3F46`, `#1A1D21`, `#FF3B30`), geometria flat industrial (`radius <= 2 px`, bordas `1–2 px`, zero gradientes/sombras) e alvos de toque `>= 44 px`.
  - 3 camadas tipográficas: renderer `5x7` dot-matrix leve (`yby_ui_dotmatrix.c`, sem `lv_canvas` em RAM), Body `Montserrat 14/16` e Metadata mono `UNSCII 8` (`sdkconfig.defaults` enxuto sem `Montserrat 20/36`).
  - Todas as 11 telas implementadas em slot único reutilizável (baixo consumo de RAM): Boot, Home, Status, Notification, Confirmation, Error, Offline, Focus, Voice Overlay (contrato visual passivo, sem microfone/ASR/LLM/TTS), Safe Mode e Diagnostic.
- **Linguagem Háptica Consistente (7 Padrões DRV2605 em `components/yby_hal`):**
  - Sequenciador hardware `WAVESEQ1..WAVESEQ8` não-bloqueante (seguro para TWDT) com 7 padrões distintos: `CLICK`, `DOUBLE_CLICK`, `CRITICAL_ALERT`, `ACTION_DONE`, `ERROR`, `FOCUS` e `BOOT_IDENTITY`.
- **Suítes de Teste Unity por Componente (`components/<comp>/test/`):**
  - Testes ESP-IDF padrão para `yby_hal`, `yby_power`, `yby_sense`, `yby_ui`, `yby_shell`, `yby_offline` e `yby_telemetry`, cobrindo fluxo nominal, falhas, degradação/Safe Mode, políticas de rádio/segurança e recuperação, todos validados em compilação `-Wall -Werror` no CI.
- **Hardening de Segurança BLE (P1–P10 em `yby_ble` + `sdkconfig.defaults`):**
  - LE Secure Connections obrigatório (`sm_sc=1`, `sm_sc_only=1`, `sm_mitm=1`, legado desabilitado, chave `>= 128 bits`).
  - Bonding persistente em NVS (`ble_store_config_init`) e Privacidade com endereço aleatório resolúvel (RPA estrito, rotação de 900 s, bloqueio de advertising se RPA indisponível e ocultação do nome no ADV quando já pareado).
  - Pareamento bloqueado por padrão e aberto apenas por ação física intencional (2 cliques curtos no botão PWR -> janela de `60 s` com PIN efêmero de 6 dígitos apenas na tela, `REDACTED` nos logs, bloqueio automático após 3 falhas e timeout automático), além de desconexão de links não autenticados em `10 s` e timeout de ociosidade configurável.
  - Todas as 6 características GATT protegidas por criptografia e autenticação (`BLE_GATT_CHR_F_*_ENC` + `BLE_GATT_CHR_F_*_AUTHEN` + verificação `is_conn_secure()` em runtime), confirmação MCP estrita com trava de concorrência (`is_confirm_busy`), auto-rejeição em timeout/desconexão sem fila offline para `APPROVED`, parser estrito de data/hora ISO e serialização JSON segura (`yby_ble_json_escape`).
- **Hardening de Energia Pré-Flash (P1–P9 em `yby_hal`, `yby_power`, `yby_sense`, `yby_shell`, `yby_ble`):**
  - Suspensão real de `ST7789V3` (`DISPOFF` + `SLPIN`), pausa de polling de touch `FT6336U` (`lv_indev_enable(..., false)`) em `BODY`/`SLEEP`, evitando gasto ocioso com tela apagada.
  - IMU `BMA423` com redução de cadência em baixa energia (`50 ms` ativo -> `100 ms` em `SLEEP`), configuração de interrupção de movimento para wake EXT1 em Light Sleep (`GPIO14` + `PWR`), e `yby_power` com ISR de PMU em IRAM (`pmu_irq_isr_notify`) + histerese de bateria baixa (`<= 15%` dispara / `>= 20%` rearma) sem spam de alertas.
  - BLE com advertising moderado (`250–300 ms`), parada explícita em pré-sleep (`yby_ble_stop_for_sleep`) e retomada automática após Light Sleep; Deep Sleep protegido contra execução em PMU Safe Mode e com isolamento de pinos em `yby_hal_isolate_pins_for_deep_sleep`.
  - Telemetria `uWh` acumulada com resto inteiro (`yby_power_accumulate_uwh`) e guia de medição real documentado em `docs/power-budget.md`.
- **Otimização Conservadora de IRAM/DIRAM — Camada 1 (`sdkconfig.defaults` + CI P0.4):**
  - Aplicadas estritamente as 8 flags conservadoras em `sdkconfig.defaults`: `CONFIG_COMPILER_OPTIMIZATION_SIZE=y`, `CONFIG_FREERTOS_PLACE_FUNCTIONS_INTO_FLASH=y`, `CONFIG_RINGBUF_PLACE_FUNCTIONS_INTO_FLASH=y`, `CONFIG_BT_NIMBLE_ROLE_CENTRAL=n`, `CONFIG_BT_NIMBLE_ROLE_OBSERVER=n`, `CONFIG_BT_CTRL_BLE_SCAN_DUPL=n`, `CONFIG_SPI_SLAVE_ISR_IN_IRAM=n` e `CONFIG_ESP_EVENT_POST_FROM_IRAM_ISR=n`.
  - Camada 2 mantida **desativada**: SPI Master ISR (`CONFIG_SPI_MASTER_ISR_IN_IRAM=y`), heap/tlsf, PMU ISR, vetores Xtensa, driver SPI Flash, cache, PSRAM, controlador BLE crítico, PHY, wake/sleep/clock e WDT/panic permanecem em IRAM.
  - Ganhos medidos (`esp32s3`, ESP-IDF `v5.4.1`, `build/yby-watch.map`): `.iram0.text` reduzido de `108.359 B` para `89.387 B` (`-18.972 B`), IRAM efetiva total de `109.386 B` para `90.414 B`, `DIRAM .text` de `93.003 B` para `74.031 B`, `DIRAM total` de `57,09%` para `51,39%`, `libfreertos.a` em IRAM de `17.935 B` para `5.914 B`, e `yby-watch.bin` reduzido em `103.168 B` (`1.119.936 B` -> `1.016.768 B`, `75%` livre na partição `factory`).
- **Hardening de QA, CI/CD e Release (P1–P8 + P0.4):**
  - 8 suítes Unity (7 componentes + 1 hardware) compiladas com `-Wall -Werror` no CI (`check_unity_compile.py`).
  - Runner de testes unitários C puros no host (`test/host/test_host_pure.c`, 93 asserções) compilado e executado no CI com `-Wall -Werror -Wextra -fsanitize=address,undefined`.
  - Parser `parse_boot_diag.py` endurecido (exige `[BOOT_INFO]` completo, `[PSRAM_DIAG] status=OK`, rejeita `SAFE_MODE` por padrão com `--allow-safe-mode` opcional e alerta `reset_reason` crítico) com 16 testes Python (`unittest`).
  - Gate estático `check_policy_gates.py` validando isolamento HAL, política MVP, paleta 6 cores, 8 suítes Unity, travamento das 8 flags da Camada 1 e bloqueio de regressão para Camada 2.
  - Gate de memória no CI (`.github/workflows/build.yml`) com três tetos (`.iram0.text <= 90000 B`, `IRAM efetiva total <= 91384 B`, `DIRAM .text <= 75000 B`), staging `release-bundle/` movido para fora de `build/` (evitando erro de permissão Docker/root) e métricas de memória registradas em `build-manifest.json`.
  - Gate automatizado `check_release_consistency.py` garantindo sincronismo entre `YBY_FW_VERSION`, `PROJECT_VER`, `CHANGELOG.md` e `docs/release-notes.md`, e bloqueando tags finais `watch-vX.Y.Z` sem evidência física.
  - Artifact CI alinhado a `flash_args` com `SHA256SUMS.txt` + `build-manifest.json` e artifact separado de debug (`yby-watch.elf`, `yby-watch.map`, `sdkconfig`).
- **Safe Mode / Degradação Graciosa (`yby_safe_mode`):**
  - Avaliação automática no boot (`boot_mode=NORMAL` vs `SAFE_MODE`) sem travar a FSM nem disparar Task Watchdog Timer.
  - Display falho -> modo headless (logs + háptico de erro + wake por PWR); BLE falho -> modo `OFFLINE` forçado preservando fila NVS; IMU falho -> gestos desativados mantendo wake por PWR; PMU falho -> bloqueio explícito de deep sleep (`yby_power_set_deep_sleep_blocked(true)`).
- **Observabilidade Estruturada (`components/yby_telemetry`):**
  - Componente leve sem acesso a GPIO/HAL emitindo `[YBY_METRIC]`, `[YBY_EVENT]` e `[YBY_ERROR]` para as 9 métricas centrais (`battery_pct`/`battery_mv`, `state`, `ble_connected`/`ble_bonded`, eventos de gestos + `gestures_total`, `offline_queue_count`/`offline_queue_dropped`, erros por componente, `boot_time_ms`, `session_time_ms`, `screen_active_ms`).
- **Diagnóstico de Boot Enriquecido (`main/yby_boot.c` + `parse_boot_diag.py`):**
  - Linha `[BOOT_INFO]` com versão do firmware, motivo de reset legível (`reset_reason`), contador persistente de resets em NVS (`reset_count`), política de rádios e `boot_mode=NORMAL|SAFE_MODE`.
  - Parser Python atualizado para validar `[BOOT_INFO]`, `[PSRAM_DIAG]` e os 10 periféricos `[BOOT_DIAG]`, coberto pela suíte de 16 testes unitários Python (`test/scripts/`).
- **Arquitetura Modular ESP-IDF v5.4.1 + FreeRTOS + LVGL 9 (`esp32s3`):**
  - `components/yby_hal`: abstração isolada de hardware para LilyGO T-Watch S3 Plus LoRa SX1262 (AXP2101, ST7789V3, FT6336U, BMA423, PCF8563, DRV2605L, MAX98357A em standby).
  - `components/yby_power`: gestão de modos (`BODY`, `AWAKE`, `LINKED`, `OFFLINE`, `SLEEP`), leitura de bateria via AXP2101 e preparo de Light/Deep Sleep.
  - `components/yby_sense`: detecção de gestos BMA423 (`RAISE_WRIST`, `WRIST_TWIST`, `DOUBLE_TAP`, `INACTIVITY`, `SLEEP_DETECTED`) com limiares configuráveis em `main/yby_config.h` e isolamento total do microfone PDM.
  - `components/yby_shell`: FSM completa (`BODY`, `AWAKE`, `LINKED`, `OFFLINE`, `SLEEP`), integração com todas as 11 telas LVGL e serviço BLE NimBLE `YBY-Watch`.
  - `components/yby_offline`: fila offline circular persistida em NVS com drenagem controlada ao reconectar BLE.
- **Diagnóstico Estruturado de Boot e PSRAM:**
  - `[BOOT_DIAG]` com os 10 periféricos padronizados (`PMU_AXP2101`, `DISPLAY_ST7789`, `TOUCH_FT6336`, `IMU_BMA423`, `RTC_PCF8563`, `HAPTIC_DRV2605`, `AUDIO_MAX98357`, `LORA_SX1262`, `GNSS_M10Q`, `MIC_PDM`).
  - `[PSRAM_DIAG]` no boot informando habilitação, modo (`QSPI` vs `OCT`), tamanho detectado e instrução explícita de ajuste sem troca automática.
  - Parser Python `test/scripts/parse_boot_diag.py` com saída em `test/results/boot-diag.json` e suíte de testes unitários `test/scripts/test_parse_boot_diag.py`.
- **Modo de Diagnóstico Serial Seguro (`yby_diag`):**
  - 10 testes individuais seguros (`display`, `touch`, `imu`, `rtc`, `haptic`, `battery`, `ble`, `offline_queue`, `state_machine`, `power`) com saída `[YBY_TEST]`, acionáveis via característica BLE de comando de teste ou 3 cliques curtos no botão físico PWR.
- **Serviço BLE GATT de Validação (6 características):**
  - Telemetria (`79627901`), Notificação (`79627902`), Confirmação MCP explícita (`79627903`), Sincronização de Hora (`79627904`), Comando de Teste (`79627905`) e Drenagem Offline (`79627906`), com logs `[BLE_EVENT]`, reinício automático de advertising e timeout de ociosidade com retorno a `BODY`.
- **Documentação de Bancada e CI:**
  - Design System (`docs/design-system.md`), fluxo de flash multiplataforma (`README.md`), mapa de hardware com seção PSRAM (`docs/hardware-map.md`), checklist executável de 11 testes físicos (`docs/bench-tests.md`), guia de calibração de gestos (`docs/gesture-calibration.md`), guia de medição real de energia (`docs/power-budget.md`), notas de release (`docs/release-notes.md`) e CI GitHub Actions com validação de YAML, paleta estrita, isolamento HAL, testes Python e build ESP-IDF v5.4.1 (`.github/workflows/build.yml`).

### Política de Segurança e Energia Preservada

- `LoRa SX1262`, `GNSS MIA-M10Q`, `Wi-Fi` e `Microfone PDM contínuo` desativados por política no MVP v0.1 (`DISABLED_BY_POLICY`).
- Zero chamadas `gpio_*` fora de `components/yby_hal/`.
- Zero referências a `esp_wifi_init` no binário final.
- Nenhuma ação sensível MCP é executada automaticamente; apenas resposta explícita do usuário.
