# Orçamento de Energia e Medição Real — YBY Watch Core v0.1

> **Regra Crítica #16:** meça consumo real em bancada antes de otimizar. **Nenhum número de medição real deve ser inventado.** Os valores abaixo separam estritamente **referência do fabricante (LilyGO)**, **metas de projeto** e a **tabela vazia de medições reais** a ser preenchida apenas com instrumento conectado ao hardware físico.

---

## 1. Parâmetros da Bateria (T-Watch S3 Plus)

- **Tensão nominal:** 3,7 V (faixa operacional típica `3,3 V – 4,2 V`)
- **Capacidade nominal (doc oficial LilyGO):** 1500 mAh (`5,55 Wh`) *(nota: `LilyGoWatchS3.cpp` calibra gauge em 940 mAh em alguns lotes — validar capacidade real impressa na célula em bancada)*.
- **Corrente máxima segura de carga (AXP2101):** `<= 125 mA` (aviso oficial LilyGO: manter abaixo de 130 mA).

---

## 2. Tabela de Medições Reais (A Preencher em Bancada)

> **Status:** `Aguardando medição em hardware físico`. Preencha apenas com medições obtidas via PPK2, multímetro em série na bateria ou medidor USB (registrando o instrumento usado na coluna `Observação`).

| Estado | Corrente média | Corrente pico | Duração | Observação |
|---|---|---|---|---|
| `AWAKE` | | | | |
| `BODY` | | | | |
| `LINKED` | | | | |
| `OFFLINE` | | | | |
| `SLEEP` | | | | |

---

## 3. Referência do Fabricante e Metas de Projeto (Não Substitui Medição Real)

| Modo YBY Watch | Estado dos Subsistemas | Referência Hardware (LilyGO / Estimativa) | Meta MVP v0.1 |
|---|---|---|---|
| `AWAKE` | CPU ativa, Display ST7789V3 ligado (PWM 65%, `YBY_DEFAULT_BRIGHTNESS_PCT`), Touch ativo, IMU ativa, BLE advertising | ~70–120 mA (estimativa típica ESP32-S3 + IPS) | `<= 100 mA` média |
| `LINKED` | Tela ligada + conexão BLE ativa (Xiaomi 12) | ~75–130 mA (estimativa) | `<= 110 mA` média |
| `OFFLINE` | Tela ligada temporariamente + gravação NVS, sem rádio TX contínuo | ~65–110 mA (estimativa) | `<= 100 mA` média |
| `BODY` | Tela apagada (`DISPOFF` + `SLPIN` + `ALDO2=OFF`), touch LVGL pausado, DRV2605/`BLDO2` em standby, IMU BMA423 monitorando gesto, BLE advertising ativo | ~2,4–8 mA (ref. LilyGO light sleep c/ touch: `2,38 mA`) | `<= 5 mA` média |
| `SLEEP` (Light Sleep) | ESP32-S3 Light Sleep, display/BL/haptic off, BLE pausado, wake por PWR (`GPIO21`, e `GPIO14` quando blob BMA423 estiver presente) | ~2,38 mA (ref. LilyGO) | `<= 3 mA` média |
| `SLEEP` (Deep Sleep) | ESP32-S3 Deep Sleep, `ALDO2/3/4/BLDO1/2/DC3 = OFF`, wake por PWR/timer | `460–530 uA` (ref. LilyGO) | `<= 600 uA` |
| Power OFF | Apenas domínio backup RTC (`VBACKUP`) | `50 uA` (ref. LilyGO) | `<= 60 uA` |

---

## 4. Como Medir em Bancada

Antes de iniciar qualquer medição:
- Confirme que `parse_boot_diag.py` retornou **PASS** e que `LORA_SX1262`, `GNSS_M10Q` e `MIC_PDM` estão `DISABLED_BY_POLICY`.
- Aguarde pelo menos **30 segundos** após entrar em cada estado antes de anotar a média, evitando transientes de transição.
- Sempre registre tensão de alimentação (`V`), versão/commit do firmware e brilho do display (`%`).

### 4.1 Medidor USB (ex.: FNB48, TC66C, ChargerLAB Power-Z)

> **Limitação importante:** o medidor USB lê a corrente entrando em **VBUS (5 V)**, que inclui perdas do carregador AXP2101 e a corrente de recarga da bateria interna. Ele serve como **triagem rápida** para `AWAKE` e `LINKED`, mas **não** mede com precisão `BODY`/`SLEEP` em uA se a bateria estiver carregando ou se o cabo USB mantiver a ponte USB-Serial ativa.

1. Carregue a bateria do T-Watch S3 Plus até **100%** (corrente de carga próxima de `0 mA` no AXP2101) — ou, em bancada avançada com tampa aberta, desconecte a bateria e alimente somente via VBUS (verificando se o AXP2101 sustenta VSYS sem bateria).
2. Conecte: `Fonte 5 V estável -> Medidor USB -> Cabo USB-C (somente alimentação ou sem monitor serial aberto para SLEEP) -> T-Watch S3 Plus`.
3. Meça cada estado por `60 s`:
   - `AWAKE`: pressione botão PWR e mantenha tela ativa (ou use `test display`).
   - `LINKED`: conecte via nRF Connect no Xiaomi 12 e mantenha link aberto por `60 s`.
   - `BODY`: aguarde `15 s` até apagar a tela.
   - `OFFLINE`: desconecte BLE e envie evento local / verifique tela offline.
   - `SLEEP`: aguarde inatividade/sono.
4. Anote corrente média (`mA`), corrente pico (`mA`), tensão VBUS (`V`) e indique `Medidor USB (VBUS 5V, bat 100%)` em `Observação`.

### 4.2 Nordic Power Profiler Kit II (PPK2) — Método Recomendado

O **PPK2** permite medir de `1 uA` até `1 A` com resolução de `100 kSPS`, capturando picos de TX BLE e médias reais de `BODY` e `SLEEP`.

**Modo Source Meter (substituindo a bateria, sem USB conectado):**
1. Com o relógio desligado e **cabo USB desconectado**, abra a tampa traseira com cuidado e desconecte o conector JST da bateria LiPo.
2. Ligue o PPK2 no modo **Source Meter** no software nRF Connect Power Profiler:
   - Configure tensão de saída para **`3,80 V`** (tensão nominal média de LiPo).
   - Conecte `VOUT` do PPK2 ao terminal positivo (`BAT+`) e `GND` ao negativo (`BAT-`) do conector de bateria do T-Watch S3 Plus (verifique a polaridade antes de habilitar a saída!).
3. Habilite `Enable power output` no Power Profiler e inicie a gravação (`Start`).
4. Capture janela de **60 s** em cada estado (`AWAKE`, `LINKED`, `OFFLINE`, `BODY`, `SLEEP`).
5. Use a seleção de janela do Power Profiler para ler **Average current** (`Corrente média`) e **Max current** (`Corrente pico`).
6. Salve o CSV/screenshot em `test/results/` (local) e preencha a tabela da Seção 2 anotando `PPK2 Source 3.80V (sem USB)`.

**Modo Ampere Meter (usando a bateria real em série):**
1. Intercale `VIN` (do polo `+` da bateria) e `VOUT` (para o `BAT+` da placa) + `GND` comum com o PPK2 em modo **Ampere Meter**.
2. Repita a captura de 60 s por estado com cabo USB desconectado.

### 4.3 Multímetro Digital (em Série na Bateria)

> **Atenção:** multímetros comuns possuem resistência interna (*burden voltage*) na faixa de `uA`/`mA` que pode causar brownout durante picos de BLE/boot (~150–250 mA). Use primeiro a faixa de `mA/A` para boot e só troque para faixa menor se o instrumento suportar sem derrubar a tensão (ou use um jumper de bypass durante o boot).

1. Com o cabo USB desconectado, abra o circuito no fio positivo da bateria (`BAT+`) e insira o multímetro em série na escala **DC mA** (ou **10 A** para o boot inicial).
2. Deixe o relógio concluir o boot completo (com jumper de bypass fechado se for medir `SLEEP` em faixa `uA`).
3. Em cada estado estável (`AWAKE`, `LINKED`, `OFFLINE`, `BODY`, `SLEEP`), aguarde estabilização por `30–60 s` e leia:
   - Valor médio estável (ou função `AVG` do multímetro).
   - Pico (`MAX` se disponível no multímetro; se o multímetro não capturar picos rápidos de BLE, registre `N/A — multímetro lento` na coluna `Corrente pico`).
4. Registre o modelo do multímetro e a escala usada na coluna `Observação`.

---

## 5. Metas de Bateria (Perfil de Uso Diário Típico)

Perfil de referência de um dia (24 h):
- 60 interações curtas/dia de 15 s em `AWAKE`/`LINKED` (~15 min/dia de tela ativa).
- ~15 h45 em modo `BODY` (pulso ativo, tela apagada, BLE em baixo duty-cycle).
- ~8 h em modo `SLEEP` (sono / inatividade prolongada).

Metas:
- **Baseline MVP v0.1 (P0):** `>= 24 horas` contínuas sem recarga (com bateria 940–1500 mAh e sem LoRa/GNSS/Wi-Fi).
- **Meta P1 (YBY Reflex):** `>= 48 horas` com ajuste fino de intervalo de advertising BLE e brilho adaptativo.
- **Meta P2 (YBY Link):** `>= 36–48 horas` com conexão BLE persistente otimizada (`slave latency` + `conn interval` negociados com Xiaomi 12).

---

## 6. Política de Rádios

| Rádio / Sensor RF | Política no MVP v0.1 | Controle de Hardware / Software |
|---|---|---|
| **BLE (NimBLE)** | **Canal principal (BLE-first)** | Ativo em `AWAKE`, `LINKED` e advertising de baixo duty-cycle em `BODY`; desligado em deep sleep. |
| **LoRa SX1262** | **DESLIGADO permanentemente** | `AXP2101 ALDO4 = OFF` no boot; pinos `GPIO1,3,4,5,7,8,9` em alta impedância; sem driver SPI carregado. |
| **GNSS (MIA-M10Q / LS550G)** | **DESLIGADO permanentemente** | `AXP2101 BLDO1 = OFF` **e** `DC3 = OFF` no boot; UART não inicializada. |
| **Wi-Fi** | **DESLIGADO permanentemente** | Não inicializado no MVP (`YBY_WIFI_ENABLED = 0`); proibido Wi-Fi permanente. |
| **Microfone PDM** | **DESLIGADO continuamente** | Sem captura contínua no MVP (`YBY_MIC_CONTINUOUS = 0`); gestos nunca acordam microfone. |

---

## 7. Política de Light Sleep e Deep Sleep

1. **Inatividade curta (`AWAKE`/`LINKED`/`OFFLINE` -> `BODY`):**
   - Após `YBY_SCREEN_TIMEOUT_MS` (padrão `15 s`) sem toque (incluindo toques gerais na tela) nem notificação/confirmação ativa, o sistema para o PWM LEDC preservando o brilho alvo (`65%`), envia `DISPOFF (0x28)` + `SLPIN (0x10)` ao ST7789V3, desliga `ALDO2` (backlight), pausa o polling de toque LVGL (`yby_ui_set_active(false)`), coloca o DRV2605/`BLDO2` em standby e entra em `BODY`.
   - O FT6336U **não** recebe comando I2C de sleep (pois não possui pino RESET conectado).
2. **Inatividade prolongada ou sono (`BODY` -> `SLEEP`):**
   - Após `YBY_SLEEP_TIMEOUT_MS` (padrão `10 min`) considerando `max(ultima_atividade_UI, ultimo_movimento_IMU)` (ou evento de sono), `yby_shell` salva a fila offline em NVS se suja (`yby_offline_flush_nvs`), ajusta o polling do IMU para `12.5 Hz`, pausa BLE quando elegível e aciona `yby_power_enter_light_sleep()`.
   - Wake garantido por `AXP2101 PMU_INT` (`GPIO21` / botão PWR). O wake via `BMA423 INT1` (`GPIO14`) só é habilitado em `EXT1` quando o recurso de detecção de movimento em hardware (blob de configuração Bosch) estiver carregado, evitando loops de wake por `DRDY`.
   - Antes de Deep Sleep: salva a fila offline em NVS (`yby_offline_flush_nvs`), encerra advertising BLE, desliga `ALDO2`, `ALDO3`, `ALDO4`, `BLDO1`, `BLDO2`, `DC3`, isola pinos RTC/SPI/I2C/LoRa/GNSS com `rtc_gpio_isolate()` para evitar fuga de corrente e configura fontes de wake.
3. **Bloqueio de Deep Sleep em Safe Mode (PMU):**
   - Se o PMU AXP2101 falhar na inicialização (`PMU_AXP2101 != OK`), `yby_safe_mode` ativa `yby_power_set_deep_sleep_blocked(true)`. Qualquer tentativa de entrar em deep sleep é recusada com `[YBY_ERROR] component=pmu code=DEEP_SLEEP_BLOCKED detail=safe_mode`, evitando corte de trilhos sem garantia de retorno.
4. **Registro de consumo e tempo de tela por modo:**
   - O componente `yby_power` contabiliza o tempo acumulado (`ms`) e `estimated_uwh` com acumulador de resto (sem truncamento inteiro em deltas curtos) a partir da tabela de referência pré-calibração (`s_mode_ref_mw[]`, a ser calibrada após medição real). `yby_shell` emite `[YBY_METRIC] name=session_time_ms` e `[YBY_METRIC] name=screen_active_ms` ao retornar para `BODY`/`SLEEP`, permitindo correlacionar tempo real de tela ativa com a corrente medida em bancada.

---

## 8. Protocolo de Otimização Pós-Baseline (Proibido Antes da Medição Real)

Os ajustes abaixo **não** são aplicados antes do preenchimento da tabela da Seção 2 com medições reais em bancada (Regra #16):

1. **Intervalo de advertising BLE (`adv_itvl_min`/`adv_itvl_max`):** calibrar após medir corrente real de `BODY` em PPK2, balanceando autonomia vs latência de reconexão no Xiaomi 12.
2. **Parâmetros de conexão BLE (`conn_params` + `slave_latency`):** negociar após medir `LINKED` estável com o host Android, garantindo entrega confiável de notificações e confirmações MCP.
3. **ESP-IDF Power Management (`esp_pm` / `CONFIG_PM_ENABLE` / `light_sleep_enable`):** avaliar somente depois de medir `BODY` e `AWAKE` em bancada, verificando impacto na estabilidade do NimBLE, SPI DMA do ST7789 e TWDT (`5 s`).
4. **Brilho adaptativo (`YBY_DEFAULT_BRIGHTNESS_PCT = 65%`):** ajustar somente após medir o delta real de corrente entre `40%`, `65%` e `80%` no painel IPS físico.
