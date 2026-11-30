# Checklist de Validação Física (Bancada) — YBY Watch Core v0.1

> **Regra Crítica #13:** nenhum periférico deve ser marcado como validado sem log real capturado no hardware físico **LilyGO T-Watch S3 Plus LoRa (SX1262)**.

---

## Registro da Sessão de Bancada

- **Data:** `[AAAA-MM-DD]`
- **Responsável:** `[Nome]`
- **Commit SHA (`git rev-parse --short HEAD`):** `[SHA]`
- **Tag / Branch:** `[Tag ou Branch — ex.: watch-v0.1.0-alpha]`
- **Sistema Operacional e Porta Serial:** `[Linux / macOS / Windows] — [<PORTA>]`
- **Smartphone de Teste BLE:** `Xiaomi 12` (app: `[nRF Connect / cliente YBY]`)
- **Instrumento de Medição de Energia:** `[Medidor USB / Nordic PPK2 / Multímetro]`

### Checklist Resumido

| # | Teste | Status (`[ ]` / `PASS` / `FAIL`) | Evidência / Arquivo |
|---:|---|---|---|
| 1 | Boot e diagnóstico (`[PSRAM_DIAG]` + `[BOOT_DIAG]`) | `[ ]` | `test/results/boot-diag.json` |
| 2 | Display ST7789 | `[ ]` | `[YBY_TEST] NAME=display` |
| 3 | Touch FT6336 | `[ ]` | `[YBY_TEST] NAME=touch` |
| 4 | PMU AXP2101 | `[ ]` | `[YBY_TEST] NAME=battery` |
| 5 | IMU BMA423 | `[ ]` | `[YBY_TEST] NAME=imu` |
| 6 | RTC PCF8563 | `[ ]` | `[YBY_TEST] NAME=rtc` |
| 7 | Vibração DRV2605 | `[ ]` | `[YBY_TEST] NAME=haptic` |
| 8 | BLE NimBLE | `[ ]` | `[YBY_TEST] NAME=ble` |
| 9 | Fila offline | `[ ]` | `[YBY_TEST] NAME=offline_queue` |
| 10 | Máquina de estados | `[ ]` | `[YBY_TEST] NAME=state_machine` |
| 11 | Consumo por modo | `[ ]` | `docs/power-budget.md` |

---

## Pré-requisitos Gerais

1. Firmware compilado com `ESP-IDF v5.4.1` (`idf.py set-target esp32s3 && idf.py build`).
2. Porta serial identificada corretamente no seu sistema (ver passo a passo Linux/macOS/Windows no [`README.md`](../README.md) — **não presuma `/dev/ttyACM0`**).
3. Para acionar os comandos `[YBY_TEST]` via BLE: pareie o Xiaomi 12 abrindo a janela física (**2 cliques curtos em PWR** -> 60 s, LE Secure Connections + bonding), conecte a `YBY-Watch` e escreva na característica **Comando de Teste** (`79627905-...`). Alternativamente, **3 cliques curtos consecutivos (< 1,5 s)** no botão físico **PWR** acionam a bateria de diagnóstico serial seguro.

---

## Teste 1 — Boot e Diagnóstico

- **Objetivo:** validar boot limpo sem resets de Watchdog/Brownout, diagnóstico de PSRAM (`[PSRAM_DIAG]`) e status dos 10 periféricos (`[BOOT_DIAG]`).
- **Pré-condições:** cabo USB-C de dados conectado, porta `<PORTA>` identificada, ambiente ESP-IDF ativo.
- **Comando:**

```bash
# Linux / macOS:
idf.py -p <PORTA> flash
idf.py -p <PORTA> monitor | tee boot.log
# (aguarde ~10s, encerre com Ctrl+] e rode o parser:)
python3 test/scripts/parse_boot_diag.py boot.log

# Windows (PowerShell):
# idf.py -p COMx flash
# idf.py -p COMx monitor | Tee-Object -FilePath boot.log
# python test/scripts/parse_boot_diag.py boot.log
```

- **Resultado esperado:**
  - Exit code `0` em `parse_boot_diag.py` e geração de `test/results/boot-diag.json` com `"overall_status": "PASS"` (caso esteja usando binário de CI, confirme antes `sha256sum -c SHA256SUMS.txt`).
  - `[BOOT_INFO]` exibindo `fw_version`, `idf_ver`, motivo do reset, `reset_count` incremental persistido em NVS, política de rádios (`lora=OFF gnss=OFF wifi=OFF mic_cont=OFF`) e `boot_mode=NORMAL` (o parser rejeita `SAFE_MODE` por padrão; use `--allow-safe-mode` apenas em diagnóstico de placa degradada).
  - `[PSRAM_DIAG]` reportando `status=OK` e tamanho esperado (`8388608` bytes / 8 MB).
  - 6 periféricos obrigatórios com `OK`: `PMU_AXP2101`, `DISPLAY_ST7789`, `TOUCH_FT6336`, `IMU_BMA423`, `RTC_PCF8563`, `HAPTIC_DRV2605`.
  - `AUDIO_MAX98357` com `OK` (standby) ou `UNAVAILABLE`.
  - 3 periféricos desabilitados por política com `DISABLED_BY_POLICY`: `LORA_SX1262`, `GNSS_M10Q`, `MIC_PDM`.
- **Como registrar o resultado:** marcar `[x] PASS` na tabela acima, anexar resumo de `test/results/boot-diag.json` e registrar o modo de PSRAM detectado em `docs/hardware-map.md`.
- **Critério de falha:** exit code `!= 0`, qualquer `FAIL` em periférico obrigatório, qualquer violação de política (`LORA_SX1262`/`GNSS_M10Q`/`MIC_PDM` diferente de `DISABLED_BY_POLICY`), erro de PSRAM ou reset por TWDT/Guru Meditation.
- **Ação de correção:** se `[PSRAM_DIAG]` falhar, siga o procedimento QSPI vs OCT em `docs/hardware-map.md` (não altere automaticamente). Se algum periférico I2C falhar, valide alimentação AXP2101 (`ALDO3`/`BLDO2`) e endereço I2C antes de tocar em pinagem.

---

## Teste 2 — Display ST7789

- **Objetivo:** validar inicialização SPI2, resolução 240x240, cores corretas, contraste da HUD LVGL 9 e controle PWM do backlight.
- **Pré-condições:** Teste 1 aprovado (`DISPLAY_ST7789 = OK`), monitor serial aberto.
- **Comando:**
  - Via BLE (característica Comando de Teste): escrever `test display`
  - Ou inspecionar visualmente a HUD logo após o boot / via sequência de diagnóstico do botão PWR.
- **Resultado esperado:**
  - Serial imprime `[YBY_TEST] NAME=display STATUS=PASS DETAIL=...`.
  - HUD visível com fundo preto puro, tipografia monocromática branca/cinza nítida (acento vermelho reservado apenas a alertas críticos), hora `HH:MM` em dot-matrix, bateria, status BLE, status FSM e botões `Status` e `Silenciar` (>= 44 px) sem artefatos ou inversão de cores.
  - Backlight varia suavemente sem cintilação visível.
- **Como registrar o resultado:** anotar `[PASS/FAIL]`, colar linha `[YBY_TEST] NAME=display ...` e registrar observação visual de brilho/orientação.
- **Critério de falha:** tela preta/branca, cores invertidas, imagem deslocada/rotacionada incorretamente ou `STATUS=FAIL`.
- **Ação de correção:** verificar `ALDO2`/`ALDO3` no AXP2101 e parâmetros de inversão/rotação em `components/yby_hal/src/yby_hal_disp_st7789.c` sem alterar pinos validados.

---

## Teste 3 — Touch FT6336

- **Objetivo:** validar leitura de toque no barramento `I2C_NUM_1`, alinhamento com botões `Status` e `Silenciar` e permanência funcional após ciclos `AWAKE -> BODY -> AWAKE`.
- **Pré-condições:** Teste 2 aprovado (`TOUCH_FT6336 = OK`), monitor serial aberto.
- **Comando:**
  - Toque em **Status** (canto inferior esquerdo) e depois em **Silenciar** (canto inferior direito).
  - Aguarde 15 s (retorno a `BODY`), acorde com clique curto em PWR ou levantar pulso e toque novamente nos dois botões.
  - Via BLE (característica Comando de Teste): escrever `test touch`.
- **Resultado esperado:**
  - Botão **Status** abre o cartão de status e dispara clique háptico; botão **Silenciar** alterna rótulo/cor e modo silencioso.
  - Em `BODY` (tela apagada), o polling LVGL de touch permanece pausado sem enviar comando de sleep I2C ao FT6336U; ao acordar, o toque retorna 100% responsivo (comprovando ausência de sleep irreversível no FT6336U).
  - Serial imprime `[YBY_TEST] NAME=touch STATUS=PASS DETAIL=...`.
- **Como registrar o resultado:** registrar taxa de acerto (ex.: `10/10 toques`), confirmação pós-`BODY` e linha `[YBY_TEST] NAME=touch ...`.
- **Critério de falha:** toques ignorados, coordenadas espelhadas/deslocadas, travamento do touch após `BODY`, ou `STATUS=FAIL`.
- **Ação de correção:** confirmar que nenhum comando de sleep I2C foi enviado ao FT6336U (`yby_hal_touch_ft6336.c`) e verificar `I2C_NUM_1` (GPIO39/40) e `ALDO3`.

---

## Teste 4 — PMU AXP2101

- **Objetivo:** validar leitura de tensão/percentual da bateria, detecção de VBUS/carga, limite seguro de corrente `<= 125 mA` e bloqueio dos trilhos proibidos (`ALDO4`, `BLDO1`, `DC3`).
- **Pré-condições:** Teste 1 aprovado (`PMU_AXP2101 = OK`), bateria LiPo conectada.
- **Comando:**
  - Via BLE (característica Comando de Teste): escrever `test battery` e depois `test power`.
  - Desconecte brevemente o USB-C (se possível via BLE) ou observe transição de `charging` no cartão `Status`.
- **Resultado esperado:**
  - Serial imprime `[YBY_TEST] NAME=battery STATUS=PASS DETAIL=...` com `bat_present=1`, `Vbat` entre `2800–4450 mV` (típico `3300–4350 mV`) e percentual `0–100%`.
  - Serial imprime `[YBY_TEST] NAME=power STATUS=PASS DETAIL=...` confirmando `aldo4_lora=0`, `bldo1_gnss=0`, `dc3_gnss=0`, `wifi_off=1` e `chg_lim=125mA` (`<= 125mA`).
  - Se testado com bateria baixa (`<= 15%` descarregando), confirmar disparo único de `LOW_BATTERY` sem spam repetitivo (rearme apenas ao subir `>= 20%` ou conectar carregador).
- **Como registrar o resultado:** anotar tensão medida (`mV`), percentual (`%`), estado `VBUS`/`charging` e linhas `[YBY_TEST]`.
- **Critério de falha:** `Vbat` absurdo (`0 mV` ou `> 4400 mV`), qualquer trilho de LoRa (`ALDO4`) ou GNSS (`BLDO1`/`DC3`) ligado (`=1`), ou falha I2C no AXP2101.
- **Ação de correção:** interromper uso imediatamente se `ALDO4`/`BLDO1`/`DC3` estiver ativo ou carga exceder `125 mA`; revisar registradores em `components/yby_hal/src/yby_hal_pmu_axp2101.c`.

---

## Teste 5 — IMU BMA423

- **Objetivo:** validar leitura de aceleração nos 3 eixos, detecção de levantar pulso, virar pulso, duplo toque, inatividade e debounce sem ativar microfone PDM.
- **Pré-condições:** Teste 1 aprovado (`IMU_BMA423 = OK`), monitor serial aberto.
- **Comando:**
  - Via BLE (característica Comando de Teste): escrever `test imu`.
  - Com o relógio no pulso, execute 10 repetições de levantar pulso (a partir de `BODY`), 5 giros de pulso e 5 duplos toques.
  - Siga o procedimento detalhado em [`docs/gesture-calibration.md`](gesture-calibration.md).
- **Resultado esperado:**
  - Serial imprime `[YBY_TEST] NAME=imu STATUS=PASS DETAIL=...` com valores coerentes (~`1000 mg` no eixo da gravidade em repouso).
  - Levantar pulso acorda de `BODY -> AWAKE` em >= 8/10 tentativas naturais; debounce bloqueia disparos duplicados (< `700 ms`).
  - Log confirma `(mic stays OFF)` em todos os gestos.
- **Como registrar o resultado:** anotar eixos em repouso (`x, y, z` em `mg`), taxa de acerto por gesto e eventuais ajustes de limiar em `docs/gesture-calibration.md`.
- **Critério de falha:** leitura congelada em `0,0,0`, falha I2C, taxa < 8/10 após calibração ou qualquer acionamento de microfone.
- **Ação de correção:** ajustar constantes `YBY_SENSE_*` em `main/yby_config.h` conforme [`docs/gesture-calibration.md`](gesture-calibration.md); se eixos estiverem invertidos pela montagem física, documentar evidência antes de ajustar sinal em `yby_sense.c`.

---

## Teste 6 — RTC PCF8563

- **Objetivo:** validar leitura/escrita de data/hora, sincronização via BLE e persistência após reinicialização física (`RST`).
- **Pré-condições:** Teste 1 aprovado (`RTC_PCF8563 = OK`), bateria backup carregada/presente.
- **Comando:**
  - Via BLE (característica Sincronização de Hora `79627904-...`): escrever `2026-11-30 22:00:00`.
  - Via BLE (característica Comando de Teste): escrever `test rtc`.
  - Pressione o botão físico **RST** e observe a hora exibida no novo boot.
- **Resultado esperado:**
  - Serial imprime `[YBY_TEST] NAME=rtc STATUS=PASS DETAIL=...` com a data/hora configurada.
  - Após pressionar **RST**, a hora é preservada na HUD e no log com desvio < 2 s (excluindo tempo de reset) e `CLKOUT` permanece desabilitado.
- **Como registrar o resultado:** anotar hora gravada, hora lida após reset e linha `[YBY_TEST] NAME=rtc ...`.
- **Critério de falha:** hora volta para `2000-01-01 00:00` após reset, bit VL ativo permanentemente ou `STATUS=FAIL`.
- **Ação de correção:** confirmar habilitação de `VBACKUP` no AXP2101 e integridade da bateria de backup do PCF8563; validar conversão BCD em `yby_hal_rtc_pcf8563.c`.

---

## Teste 7 — Vibração DRV2605

- **Objetivo:** validar acionamento háptico via DRV2605 (`BLDO2` + I2C0 `0x5A`) e respeito estrito ao modo **Silenciar**.
- **Pré-condições:** Teste 1 aprovado (`HAPTIC_DRV2605 = OK`).
- **Comando:**
  - Via BLE (característica Comando de Teste): escrever `test haptic`.
  - Toque em **Silenciar** na HUD (ativando modo silencioso) e envie uma notificação comum via BLE.
- **Resultado esperado:**
  - Pulso tátil perceptível ao executar `test haptic` e linha `[YBY_TEST] NAME=haptic STATUS=PASS DETAIL=...`.
  - Com modo silencioso ativo, notificações comuns exibem aviso visual sem disparar vibração.
- **Como registrar o resultado:** anotar percepção tátil (nítida/fraca/ausente), comportamento em modo silencioso e linha `[YBY_TEST] NAME=haptic ...`.
- **Critério de falha:** ausência de vibração, travamento I2C ou vibração indevida em notificação comum com modo silencioso ativo.
- **Ação de correção:** confirmar `BLDO2=ON` durante o pulso em `yby_hal_pmu_axp2101.c` e biblioteca ERM (`library 1`) em `yby_hal_haptic_drv2605.c`.

---

## Teste 8 — BLE NimBLE (Endurecido: SC + MITM + Bonding + RPA Estrito + Pareamento Físico)

- **Objetivo:** validar advertising com Privacy/RPA estrito (sem fallback silencioso para MAC estático), bloqueio de pareamento sem ação física, timeout curto (`10 s`) para conexões não autenticadas, janela de pareamento por 2 cliques no botão PWR (`60 s`) com LE Secure Connections + MITM e bonding persistente em NVS, proteção `_ENC | _AUTHEN` nas 6 características GATT, validação de Time Sync, confirmação MCP fail-safe, drenagem offline pós-subscrição CCCD e reconexão automática.
- **Pré-condições:** firmware rodando, Xiaomi 12 com nRF Connect (ou cliente YBY) próximo (< 2 m).
- **Comando:**
  1. **Teste negativo (slot sem autenticação):** conecte com um smartphone não pareado **sem** abrir a janela física e não autentique -> confirme que a FSM **não** entra em `LINKED`, leituras/escritas GATT retornam `INSUFFICIENT_AUTHEN`, tentativas de pareamento registram `PAIRING_LOCKED`, e a conexão é encerrada em `<= 10 s` (`UNAUTH_CONN_TIMEOUT`).
  2. Acione **2 cliques curtos no botão físico PWR** (`<= 1,2 s`) para abrir a janela de pareamento por `60 s` (a tela permanece acesa durante a janela de 60 s sem apagar aos 15 s; a passkey de 6 dígitos aparece **apenas na tela do relógio** e sai como `passkey=REDACTED` no log serial).
  3. **Teste negativo (higiene de passkey):** erre propositalmente a passkey 1 vez e confirme que a tentativa seguinte gera um **novo PIN** diferente (3 falhas consecutivas travam automaticamente a janela com `PAIRING_RETRY_LIMIT`).
  4. Localize `YBY-Watch` no Xiaomi 12, conecte e conclua o pareamento **LE Secure Connections + MITM** inserindo a passkey exibida na tela.
  5. Leia a característica **Telemetria** (`79627901-...`).
  6. Escreva `YBY|Teste BLE OK` em **Notificação** (`79627902-...`).
  7. **Teste negativo (Time Sync inválido):** escreva `2026-02-30 25:99:99` em **Sincronização de Hora** (`79627904-...`) e confirme rejeição ATT (`TIMESYNC_INVALID`); em seguida envie uma data válida (`2026-11-30 22:00:00`).
  8. Escreva `42:Permitir acao teste?` (ou `42:EXEC|NODE|dry-run`) em **Confirmação MCP** (`79627903-...`) e observe que **nenhuma resposta é enviada até toque explícito em `CONFIRMAR` ou `CANCELAR`**; valide também que **timeout de 30 s** ou **desconexão BLE** auto-rejeita (`REJECTED:42`) e **nunca** enfileira `APPROVED` offline.
  9. Escreva `test ble` em **Comando de Teste** (`79627905-...`).
  10. Desconecte no Xiaomi 12, aguarde 5 s e reconecte **sem abrir novamente a janela de pareamento** (validando bonding persistente + resolução RPA + advertising sem expor nome em texto claro quando já pareado).
- **Resultado esperado:**
  - Logs estruturados `[BLE_EVENT]`, `[YBY_EVENT] type=ble ...` e `[YBY_METRIC] name=ble_connected ...` (com `passkey=REDACTED` e `TYPE=ENC_CHANGE ... auth=1 key=16`).
  - Pareamento aceito somente com janela física aberta; bond preservado após desconexão/reboot; conexões sem autenticação encerradas em `<= 10 s`.
  - Notificação exibida na HUD com botão `OK`.
  - Confirmação MCP responde `APPROVED:42` somente após toque físico explícito com link autenticado ativo, e responde `REJECTED:42` em recusa, timeout (`30 s`) ou preempção.
  - Serial imprime `[YBY_TEST] NAME=ble STATUS=PASS DETAIL=...` reportando `sc=1 enc=1 auth=1 bond=1 rpa=1`.
  - Advertising reinicia automaticamente após desconexão e permite reconexão automática de peer pareado sem reiniciar o relógio.
- **Como registrar o resultado:** anotar RSSI aproximado, confirmação dos testes negativos (`PAIRING_LOCKED`, `UNAUTH_CONN_TIMEOUT`, novo PIN, `TIMESYNC_INVALID`), sucesso do pareamento SC+MITM/passkey, reconexão com bond, comportamento MCP e linha `[YBY_TEST] NAME=ble ...`.
- **Critério de falha:** dispositivo anuncia com MAC estático sem RPA, entra em `LINKED` antes de `ENC_CHANGE` autenticado, aceita pareamento de peer desconhecido com janela fechada, vaza passkey no log serial, permite leitura/escrita GATT sem MITM, aprova MCP sem toque ou enfileira `APPROVED` offline, aceita data/hora inválida, perde bond após reboot ou falha na reconexão.
- **Ação de correção:** verificar `sdkconfig.defaults` (NimBLE SC_ONLY/NVS persist/RPA/MAX_CCCDS=16/MTU=256 ativos, Wi-Fi desabilitado), limpar bond antigo no Android caso a flash tenha sido apagada (`erase-flash`) e inspecionar `[BLE_EVENT]`/`[YBY_ERROR]` em `components/yby_shell/src/yby_ble.c`.

---

## Teste 9 — Fila Offline

- **Objetivo:** validar enfileiramento persistente em NVS quando desconectado do BLE, sobrevivência a reboot e drenagem ordenada ao reconectar.
- **Pré-condições:** Teste 8 aprovado, Xiaomi 12 inicialmente desconectado.
- **Comando:**
  1. Com BLE desconectado, toque 3 vezes em **Status** para gerar eventos locais na fila offline.
  2. Verifique incremento do contador `Q:N` na HUD e execute `test offline_queue` (via botão PWR ou após reconectar).
  3. Pressione **RST** ainda desconectado e verifique que `Q:N` permanece preservado após o reboot.
  4. Reconecte o Xiaomi 12 e habilite **Notify (CCCD)** na característica de **Drenagem Offline** (`79627906-...`) — a drenagem automática dispara somente após link autenticado + subscrição CCCD (evitando descarte de eventos sem receptor), entregando JSON escapado. Opcionalmente escreva `drain` na característica (`79627906-...`) para acionar drenagem manual.
- **Resultado esperado:**
  - Eventos sobrevivem ao reboot na partição NVS `offline`.
  - Ao reconectar ou acionar drenagem, todos os eventos são entregues em ordem e o contador volta para `Q:0`.
  - Serial imprime `[YBY_TEST] NAME=offline_queue STATUS=PASS DETAIL=...`.
- **Como registrar o resultado:** registrar contagem antes/depois do reboot, contagem drenada na reconexão, `dropped_count` e linha `[YBY_TEST] NAME=offline_queue ...`.
- **Critério de falha:** perda silenciosa de eventos após reboot, falha de drenagem no BLE, ou `dropped_count` sem contabilização explícita em caso de overflow.
- **Ação de correção:** verificar inicialização da partição `offline` em `partitions.csv` e flush NVS em `components/yby_offline/src/yby_offline.c`.

---

## Teste 10 — Máquina de Estados

- **Objetivo:** validar todas as transições determinísticas da FSM (`BODY`, `AWAKE`, `LINKED`, `OFFLINE`, `SLEEP`) e retorno automático a `BODY` após timeout de tela.
- **Pré-condições:** Testes 1, 5 e 8 aprovados.
- **Comando:**
  1. Observe boot inicial em `AWAKE`.
  2. Conecte BLE no Xiaomi 12 -> observe transição `AWAKE -> LINKED`.
  3. Desconecte BLE -> observe transição `LINKED -> OFFLINE`.
  4. Não toque na tela por 15 s (`YBY_SCREEN_TIMEOUT_MS`) -> observe transição `OFFLINE -> BODY` (backlight apaga).
  5. Acorde com botão PWR ou levantar pulso -> observe retorno para `AWAKE`/`OFFLINE`.
  6. Deixe imóvel sobre a mesa pelo tempo `YBY_SLEEP_TIMEOUT_MS` (ou execute `test state_machine` via BLE/botão).
- **Resultado esperado:**
  - Transições registradas claramente no log serial (`FSM transition: ...`) sem resets por TWDT.
  - Serial imprime `[YBY_TEST] NAME=state_machine STATUS=PASS DETAIL=...`.
- **Como registrar o resultado:** registrar a sequência observada das transições, tempo real até `BODY` e linha `[YBY_TEST] NAME=state_machine ...`.
- **Critério de falha:** estado travado sem retorno a `BODY`, transição inválida, travamento de UI ou acionamento de Watchdog.
- **Ação de correção:** revisar timeouts em `main/yby_config.h` e tratamento de eventos em `components/yby_shell/src/yby_shell.c`.

---

## Teste 11 — Consumo por Modo

- **Objetivo:** medir corrente média e pico reais nos estados `AWAKE`, `BODY`, `LINKED`, `OFFLINE` e `SLEEP` antes de qualquer otimização (Regra Crítica #12).
- **Pré-condições:** Testes 1, 4, 8 e 10 aprovados; instrumento de medição (Medidor USB, PPK2 ou Multímetro) pronto conforme [`docs/power-budget.md`](power-budget.md).
- **Comando:**
  - Execute `test power` antes da medição para confirmar `ALDO4=0`, `BLDO1=0`, `DC3=0`.
  - Meça cada modo por pelo menos 60 s seguindo os procedimentos de [`docs/power-budget.md`](power-budget.md).
- **Resultado esperado:**
  - Todos os 5 modos (`AWAKE`, `BODY`, `LINKED`, `OFFLINE`, `SLEEP`) medidos com valores reais (sem estimativas inventadas).
  - Linha `[YBY_TEST] NAME=power STATUS=PASS DETAIL=...` registrada junto com os números.
- **Como registrar o resultado:** preencher a tabela de medições reais em [`docs/power-budget.md`](power-budget.md) com corrente média, corrente pico, duração, tensão da bateria e observações.
- **Critério de falha:** consumo anormalmente alto em `BODY`/`SLEEP` (indicando trilho LoRa/GNSS ativo, fuga em GPIO ou ausência de apagamento do backlight).
- **Ação de correção:** verificar `ALDO2`, `ALDO4`, `BLDO1`, `DC3` e isolamento de GPIOs em `components/yby_hal/src/yby_hal.c`; não otimizar cegamente sem repetir a medição após cada ajuste.
