# YBY Watch — Design System (Nothing-Inspired Industrial Monochrome)

Identidade visual própria do **YBY Watch Core v0.1** para o display IPS 240×240 (`ST7789V3`, LVGL 9): monocromática, industrial, tipográfica, silenciosa, precisa, funcional e discretamente cyberpunk — inspirada na estética Nothing OS, sem copiar a marca.

---

## 1. Paleta Estrita (6 Tokens Únicos)

| Token | Hex | Uso Exclusivo |
|---|---|---|
| `YBY_COLOR_BG` | `#000000` | Fundo absoluto de todas as telas e superfícies |
| `YBY_COLOR_FG` | `#FFFFFF` | Texto primário, hora dot-matrix, borda de ação principal |
| `YBY_COLOR_MUTED` | `#8A8F98` | Texto secundário, rótulos técnicos, metadados |
| `YBY_COLOR_DIM` | `#3A3F46` | Estado inativo, borda secundária, pontos desligados |
| `YBY_COLOR_LINE` | `#1A1D21` | Linhas divisórias (`1 px`), fundo flat de botões secundários |
| `YBY_COLOR_CRITICAL` | `#FF3B30` | **Exclusivo** para bateria crítica (`<= 15%`), erro, SOS ou falha crítica |

### Regras Invioláveis
- **Nenhum** azul, roxo, verde, amarelo ou gradiente em qualquer componente UI.
- **Zero** sombras, gradientes, ícones decorativos ou bordas arredondadas grandes (`radius <= 2 px`).
- **Zero** menus profundos; **uma pergunta** e **uma ação principal** por tela.
- Alvos de toque sempre **`>= 44 px`** de altura.

---

## 2. Tipografia (3 Camadas, Máx. 2 Famílias / 3 Tamanhos / 2 Pesos por Tela)

| Camada | Implementação LVGL | Uso | Peso / Flash |
|---|---|---|---|
| **1. Display (Dot-Matrix)** | Renderer custom `5×7` em `yby_ui_dotmatrix.c` (`LV_EVENT_DRAW_MAIN`, sem `lv_canvas`) | Hora `HH:MM`, logo `YBY`, contador `MM:SS` | ~3 KB Flash / 0 B framebuffer extra |
| **2. Body (Geométrica Sans)** | `lv_font_montserrat_16` e `lv_font_montserrat_14` | Mensagens curtas, confirmações, botões principais | Built-in LVGL 9 |
| **3. Metadata (Mono)** | `lv_font_unscii_8` (`CONFIG_LV_FONT_UNSCII_8=y`) | Labels técnicos em `UPPERCASE`, barra de status, códigos | ~2,5 KB Flash (built-in LVGL 9) |

Regras tipográficas:
- Labels técnicos sempre em **UPPERCASE MONO**.
- Hora principal sempre em **DOT-MATRIX GRANDE**.
- Status em **MONO PEQUENO**.
- Texto principal em **SANS GEOMÉTRICA**.

---

## 3. Telas Obrigatórias (11 Telas Flat 240×240)

| # | Tela | Elementos Obrigatórios | Ações |
|---|---|---|---|
| 1 | **Boot Screen** | Logo `YBY` dot-matrix, versão do firmware, resumo dos periféricos, status final (`READY` / `DEGRADED` / `ERROR`) | Transição automática para Home ou Safe Mode |
| 2 | **Home Screen** | Status bar (`YBY`, `BLE`, bateria), hora grande dot-matrix, botões `STATUS` e `SILENCIAR` | Abrir Status / alternar Silêncio |
| 3 | **Status Screen** | Estado FSM, bateria, BLE SC/Bond, fila offline, política rádios `OFF` | `DIAG` / `VOLTAR` |
| 4 | **Notification Screen** | Título, mensagem curta | Ação principal (`OK`) + secundária (`DESCARTAR`) |
| 5 | **Confirmation Screen** | Ação solicitada, alvo, parâmetros principais | `CONFIRMAR` / `CANCELAR` (sempre explícito) |
| 6 | **Error Screen** | Código do erro, componente afetado, ação sugerida (acento `#FF3B30`) | `REINICIAR` / `IGNORAR` |
| 7 | **Offline Screen** | Status `OFFLINE`, contagem de eventos na fila NVS, hora da última sync | `TENTAR NOVAMENTE` |
| 8 | **Focus Screen** | Tempo restante em dot-matrix (`MM:SS`), status `FOCUS`, notificações silenciadas | `ENCERRAR` |
| 9 | **Voice Overlay** *(passivo no v0.1)* | Estados `LISTENING` / `PROCESSING` / `RESPONDING`, transcrição parcial opcional, indicador de erro | Contrato visual pronto; **sem microfone/ASR/LLM/TTS ativos** |
| 10 | **Safe Mode Screen** | Status `SAFE MODE` (`#FF3B30`), lista de componentes degradados, ação sugerida | `REINICIAR` |
| 11 | **Diagnostic Screen** | Lista dos 10 testes seguros com status individual (`--` / `PASS` / `FAIL`) | `EXECUTAR TESTE` / `VOLTAR` |

---

## 4. Linguagem Háptica (DRV2605 Hardware Sequencer)

Todos os 7 padrões rodam no sequenciador interno `WAVESEQ1..WAVESEQ8` do **DRV2605** (não bloqueantes, seguros para TWDT):

| Evento | Enum (`yby_hal.h`) | Padrão Tátil |
|---|---|---|
| Toque confirmado | `YBY_HAPTIC_CLICK` | Click curto (efeito 1) |
| Notificação importante | `YBY_HAPTIC_DOUBLE_CLICK` | Dois pulsos curtos (1 → pausa → 1) |
| Alerta crítico | `YBY_HAPTIC_CRITICAL_ALERT` | Três pulsos fortes (14 → pausa → 14 → pausa → 14) |
| Ação concluída | `YBY_HAPTIC_ACTION_DONE` | Pulso longo suave (47) |
| Erro / falha crítica | `YBY_HAPTIC_ERROR` | Pulso longo forte (15) |
| Modo foco | `YBY_HAPTIC_FOCUS` | Pulso descendente (70 → 74) |
| Boot concluído | `YBY_HAPTIC_BOOT_IDENTITY` | Padrão de identidade YBY (1 → pausa → 10 → 47) |
