# Changelog

Todas as mudanças relevantes do **YBY Watch Core** são registradas neste arquivo.

Formato baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/).

---

## [watch-v0.1.0-alpha] — Preparação P0.1 (Validação Física Pendente)

### Adicionado

- **Arquitetura Modular ESP-IDF v5.4.1 + FreeRTOS + LVGL 9 (`esp32s3`):**
  - `components/yby_hal`: abstração isolada de hardware para LilyGO T-Watch S3 Plus LoRa SX1262 (AXP2101, ST7789V3, FT6336U, BMA423, PCF8563, DRV2605L, MAX98357A em standby).
  - `components/yby_power`: gestão de modos (`BODY`, `AWAKE`, `LINKED`, `OFFLINE`, `SLEEP`), leitura de bateria via AXP2101 e preparo de Light/Deep Sleep.
  - `components/yby_sense`: detecção de gestos BMA423 (`RAISE_WRIST`, `WRIST_TWIST`, `DOUBLE_TAP`, `INACTIVITY`, `SLEEP_DETECTED`) com limiares configuráveis em `main/yby_config.h` e isolamento total do microfone PDM.
  - `components/yby_shell`: FSM completa (`BODY`, `AWAKE`, `LINKED`, `OFFLINE`, `SLEEP`), 5 telas LVGL mínimas e serviço BLE NimBLE `YBY-Watch`.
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
  - Fluxo de flash multiplataforma (`README.md`), mapa de hardware com seção PSRAM (`docs/hardware-map.md`), checklist executável de 11 testes físicos (`docs/bench-tests.md`), guia de calibração de gestos (`docs/gesture-calibration.md`), guia de medição real de energia (`docs/power-budget.md`), notas de release (`docs/release-notes.md`) e CI GitHub Actions (`.github/workflows/build.yml`).

### Política de Segurança e Energia Preservada

- `LoRa SX1262`, `GNSS MIA-M10Q`, `Wi-Fi` e `Microfone PDM contínuo` desativados por política no MVP v0.1 (`DISABLED_BY_POLICY`).
- Zero chamadas `gpio_*` fora de `components/yby_hal/`.
- Zero referências a `esp_wifi_init` no binário final.
- Nenhuma ação sensível MCP é executada automaticamente; apenas resposta explícita do usuário.
