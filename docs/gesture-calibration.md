# Guia de Calibração de Gestos (BMA423) — YBY Watch Core v0.1

Os limiares iniciais em `main/yby_config.h` são **pontos de partida conservadores** baseados em `1g = 1000 mg` a `20 Hz` (`YBY_SENSE_SAMPLE_PERIOD_MS = 50`). Eles **devem ser calibrados no hardware físico** no pulso real antes de evoluir para a fase P1.

> **Regra Crítica:** nenhum gesto pode ativar o microfone PDM. Todos os eventos emitidos por `yby_sense` passam exclusivamente pela fila da FSM em `yby_shell`, registrando no log serial o evento estruturado `[YBY_EVENT] type=gesture name=<gesto>` e o contador `[YBY_METRIC] name=gestures_total value=<N>` (`wrist_raise`, `wrist_twist`, `double_tap`, `inactivity`, `sleep_detected`).

---

## 1. Constantes Configuráveis (`main/yby_config.h`)

| Constante | Valor Inicial | Unidade | Função |
|---|---:|---|---|
| `YBY_SENSE_SAMPLE_PERIOD_MS` | `50` | ms | Período de amostragem do BMA423 (20 Hz) |
| `YBY_GESTURE_DEBOUNCE_MS` | `700` | ms | Janela mínima entre dois gestos consecutivos |
| `YBY_SENSE_MOTION_DELTA_MG` | `120` | mg | Soma `|dx|+|dy|+|dz|` mínima para considerar movimento |
| `YBY_SENSE_RAISE_Z_MIN_MG` | `550` | mg | Valor mínimo do eixo `Z` com o mostrador voltado ao usuário |
| `YBY_SENSE_RAISE_DELTA_Z_MG` | `350` | mg | Incremento mínimo de `Z` entre amostras para detectar levantar pulso |
| `YBY_SENSE_TWIST_DELTA_X_MG` | `700` | mg | Variação `|dx|` mínima para detectar giro de pulso |
| `YBY_SENSE_TAP_PEAK_MG` | `1650` | mg | Pico de impacto `|dz|` para reconhecer toque na carcaça |
| `YBY_SENSE_DOUBLE_TAP_MIN_MS` | `80` | ms | Intervalo mínimo entre o 1º e o 2º toque (evita rebote) |
| `YBY_SENSE_DOUBLE_TAP_MAX_MS` | `450` | ms | Intervalo máximo entre o 1º e o 2º toque |
| `YBY_INACTIVITY_THRESHOLD_MS` | `120000` | ms | Tempo sem movimento para emitir `INACTIVITY` (2 min) |
| `YBY_SLEEP_DETECTION_MS` | `900000` | ms | Tempo contínuo imóvel para emitir `SLEEP_DETECTED` (15 min) |

---

## 2. Verificação Inicial dos Eixos em Repouso

Antes de calibrar qualquer gesto, confirme a orientação física do BMA423 na sua unidade:

1. Coloque o relógio sobre uma mesa plana com a tela voltada **para cima**.
2. Execute `test imu` via BLE (característica `79627905-...`) ou via sequência de diagnóstico do botão PWR.
3. Observe a linha `[YBY_TEST] NAME=imu STATUS=PASS DETAIL=... accel=(x,y,z)mg`:
   - Esperado com tela para cima: `x ~ 0 mg`, `y ~ 0 mg`, `z ~ +1000 mg` (ou `-1000 mg` caso o eixo Z esteja invertido no lote físico — se `z` for negativo, documente antes de ajustar o sinal).
4. Repita com o relógio no pulso, braço caído ao lado do corpo, e anote o `z` basal.

---

## 3. Procedimentos de Calibração por Gesto

### 3.1 Levantar Pulso (`RAISE_WRIST`)

1. Coloque o relógio no pulso usado normalmente (esquerdo ou direito) e aguarde entrar em `BODY`.
2. Faça 10 movimentos naturais de olhar a hora (pausa de 2 s entre cada tentativa).
3. Ajuste:
   - Se **não acorda** com movimento natural: reduza `YBY_SENSE_RAISE_DELTA_Z_MG` em passos de `50 mg` (ex.: `350 -> 300`) ou `YBY_SENSE_RAISE_Z_MIN_MG` (`550 -> 450`).
   - Se **acorda fácil demais** ao digitar ou caminhar: aumente `YBY_SENSE_RAISE_DELTA_Z_MG` em passos de `50 mg` (ex.: `350 -> 400`) e `YBY_SENSE_RAISE_Z_MIN_MG` (`550 -> 650`).
4. Meta: **>= 8/10 acertos naturais** e **<= 1 falso positivo em 10 min de caminhada/digitação**.

### 3.2 Virar Pulso (`WRIST_TWIST`)

1. Com o relógio em `AWAKE`, execute 10 giros rápidos de antebraço (rotação lateral para voltar à tela inicial).
2. Ajuste `YBY_SENSE_TWIST_DELTA_X_MG`:
   - Pouca sensibilidade: reduza em passos de `100 mg` (mínimo recomendado `450 mg`).
   - Disparos acidentais ao gesticular: aumente em passos de `100 mg` (ex.: `700 -> 850 mg`).

### 3.3 Duplo Toque (`DOUBLE_TAP`)

1. Execute 10 sequências de dois toques firmes com o dedo na lateral/vidro do relógio.
2. Observe o comportamento:
   - Se um único toque gerar falso duplo toque: aumente `YBY_SENSE_DOUBLE_TAP_MIN_MS` (`80 -> 120 ms`) ou aumente `YBY_SENSE_TAP_PEAK_MG` (`1650 -> 1900 mg`).
   - Se o segundo toque for ignorado: reduza `YBY_SENSE_TAP_PEAK_MG` em passos de `150 mg` ou amplie `YBY_SENSE_DOUBLE_TAP_MAX_MS` (`450 -> 550 ms`).

### 3.4 Inatividade (`INACTIVITY`)

1. Deixe o relógio imóvel sobre uma mesa (sem vibração externa) e monitore o log serial.
2. Confirme se o ruído de fundo do BMA423 em repouso fica abaixo de `YBY_SENSE_MOTION_DELTA_MG`.
   - Se `INACTIVITY` nunca disparar na mesa, o ruído do acelerômetro excede `120 mg`: aumente `YBY_SENSE_MOTION_DELTA_MG` em passos de `30 mg` (ex.: `150` ou `180 mg`).
3. Para testes rápidos de bancada, reduza temporariamente `YBY_INACTIVITY_THRESHOLD_MS` (ex.: `30000U`) e restaure para `120000U` após validar.

### 3.5 Sono (`SLEEP_DETECTED`)

1. Valide primeiro que `INACTIVITY` dispara de forma limpa e previsível.
2. Mantenha o relógio imóvel pelo intervalo `YBY_SLEEP_DETECTION_MS` (padrão `900000 ms` = 15 min; para teste rápido de bancada pode-se usar `60000U` e depois restaurar).
3. Confirme que:
   - A fila offline é gravada em NVS (`yby_offline_flush_nvs`) antes da transição `BODY -> SLEEP`.
   - Qualquer movimento real acima de `YBY_SENSE_MOTION_DELTA_MG` reinicia o contador de inatividade/sono.

---

## 4. Como Evitar Falsos Positivos

- **Debounce global (`YBY_GESTURE_DEBOUNCE_MS`):** mantenha `>= 600 ms` para impedir múltiplos disparos durante o retorno do braço após um gesto.
- **Separação entre giro e toque:** `WRIST_TWIST` já exige `dz < YBY_SENSE_TAP_PEAK_MG`, evitando que uma batida forte seja interpretada simultaneamente como giro.
- **Digitação e caminhada:** teste explicitamente 5 minutos digitando no teclado e 5 minutos caminhando com o relógio no pulso; conte falsos acendimentos da tela antes de congelar os limiares.
- **Vibração háptica:** após um pulso forte do DRV2605, o debounce e o pico `YBY_SENSE_TAP_PEAK_MG` evitam que a própria vibração dispare `DOUBLE_TAP`. Se ocorrer, aumente `YBY_SENSE_TAP_PEAK_MG`.

---

## 5. Tabela de Registro de Limiares Reais (Bancada)

Preencha apenas após medição no hardware físico:

| Parâmetro / Gesto | Valor Testado | Acertos (ex.: 9/10) | Falsos Positivos (10 min) | Decisão Final |
|---|---:|---:|---:|---|
| Eixos repouso mesa `(x, y, z)` mg | | — | — | |
| `YBY_SENSE_MOTION_DELTA_MG` | | — | | |
| `YBY_SENSE_RAISE_Z_MIN_MG` / `RAISE_DELTA_Z_MG` | | | | |
| `YBY_SENSE_TWIST_DELTA_X_MG` | | | | |
| `YBY_SENSE_TAP_PEAK_MG` / janela `MIN–MAX` | | | | |
| `YBY_GESTURE_DEBOUNCE_MS` | | — | | |
| `YBY_INACTIVITY_THRESHOLD_MS` | | — | | |
| `YBY_SLEEP_DETECTION_MS` | | — | | |
