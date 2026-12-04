# YBY Watch — Design System (Nothing-Inspired Industrial Monochrome)

Identidade visual própria do **YBY Watch Core v0.1** para o display IPS 240×240 (`ST7789V3`, LVGL 9): monocromática, industrial, tipográfica, silenciosa, precisa e funcional — inspirada na linguagem Nothing OS sem copiar a marca.

Mapa U0/U1 (docs + Excalidraw): [ui/README.md](ui/README.md). Draft de tokens web espelhado em `yby-seed/docs/ui/` (sem runtime).

## Governança compartilhada (seed ↔ watch)

- **Princípio:** Function over Form.
- **SoT narrativa (web/agentes):** [yby-seed `docs/ui/DESIGN.md`](https://github.com/FRANK1-AZZA-Tekk/yby-seed/blob/main/docs/ui/DESIGN.md) — formato DESIGN.md; mesma paleta U0.
- **SoT hex firmware:** este documento + `components/yby_ui/src/yby_ui_theme.h` (`YBY_HEX_*`). Hex **não** mudam sem PR coordenado seed+watch.
- **Rejeitado como visual:** Atmospheric Glass / glassmorphism (`backdrop-filter`, blur, roxo/rosa, sombra soft, Inter obrigatório).
- **Legado fora do produto:** Zero UI / Silicon Green `#00FF66` (vault) — **não** é token do watch nem do cockpit.
- **Touch:** piso físico watch `YBY_UI_TOUCH_MIN_PX = 44`; Action Row tipicamente `48–52` px. Cockpit web alinha `--yby-touch-min: 48px` (meta WCAG/tap; DPI diferente).
- **Estados de IA (voz):** `LISTENING` / `PROCESSING` / `RESPONDING` — tipografia + háptica; sem gradiente de “energia” de marca.
- **Transporte:** ver [TRANSPORT.md](TRANSPORT.md) — BLE MVP atual; MQTT/Wi‑Fi = alvo do contrato seed (sem binário nesta onda).

---

## 1. Tokens de Cor (Paleta Estrita — 6 Tokens Únicos)

Fonte no código: `components/yby_ui/src/yby_ui_theme.h`.

| Token | Hex | Uso Exclusivo |
|---|---|---|
| `YBY_HEX_BG` | `#000000` | Fundo absoluto de todas as telas e superfícies |
| `YBY_HEX_FG` | `#FFFFFF` | Texto primário, hora dot-matrix, ação principal |
| `YBY_HEX_MUTED` | `#8A8F98` | Texto secundário, rótulos técnicos, metadados |
| `YBY_HEX_DIM` | `#3A3F46` | Estado inativo, borda secundária, pontos desligados |
| `YBY_HEX_LINE` | `#1A1D21` | Linhas divisórias (`1 px`), fundo flat de botões secundários |
| `YBY_HEX_CRITICAL` | `#FF3B30` | **Exclusivo** para bateria crítica (`<= 15%`), erro, SOS ou falha crítica |

### Regras Invioláveis
- **Zero** azul, roxo, verde, ciano, amarelo ou gradiente (incluindo estado `LV_STATE_PRESSED`, estilizado explicitamente com os 6 tokens).
- **Zero** sombras (`shadow_width = 0`), bordas arredondadas grandes (`radius <= 2 px`) ou ícones decorativos.
- **Zero** menus profundos; **uma pergunta** e **uma ação principal** por tela.
- Alvos de toque sempre **`>= 44 px`** (`YBY_UI_TOUCH_MIN_PX = 44`).

---

## 2. Tipografia (3 Camadas — Máx. 2 Famílias / 3 Tamanhos / 2 Pesos por Tela)

| Camada | Implementação LVGL | Uso | Peso / Flash |
|---|---|---|---|
| **1. Display (Dot-Matrix)** | Renderer `5×7` em `yby_ui_dotmatrix.c` (`LV_EVENT_DRAW_MAIN`, sem `lv_canvas`, alfabeto `0-9 A-Z : - . %`) | Hora `HH:MM`, logo `YBY`, contador Focus `MM:SS` | ~3 KB Flash / 0 B framebuffer extra |
| **2. Body (Sans Geométrica)** | `lv_font_montserrat_16` (primário) e `lv_font_montserrat_14` (secundário/botões) | Mensagens curtas, confirmações, botões | Built-in LVGL 9 |
| **3. Metadata (Mono Técnico)** | `lv_font_unscii_8` (`CONFIG_LV_FONT_UNSCII_8=y`) | Status bar, rótulos técnicos em `UPPERCASE`, códigos | ~2,5 KB Flash (built-in LVGL 9) |

---

## 3. Tokens de Espaçamento e Grid (`240×240`)

| Token (`yby_ui_theme.h`) | Valor | Aplicação |
|---|---:|---|
| `YBY_UI_SCREEN_W` / `H` | `240 px` | Resolução física ST7789V3 |
| `YBY_UI_MARGIN_X` | `8 px` | Margem lateral de botões, divisores e containers |
| `YBY_UI_PAD_X` | `10 px` | Margem lateral de texto/conteúdo |
| `YBY_UI_CONTENT_W` | `220 px` | Largura útil de texto (`240 - 2*10`) |
| `YBY_UI_BAR_W` | `224 px` | Largura útil de divisores, banners e ação única (`240 - 2*8`) |
| `YBY_UI_STATUS_BAR_H` | `28 px` | Altura fixa da barra superior + divisor em `y=28` |
| `YBY_UI_DIVIDER_BOTTOM_Y` | `174 px` | Divisor superior da `YBY Action Row` nas telas operacionais |
| `YBY_UI_ACTION_H` | `48 px` | Altura padrão de botões (`>= 44 px`, `50 px` na Home) |
| `YBY_UI_ACTION_GAP` | `8 px` | Espaço horizontal entre ação secundária e principal |
| `YBY_UI_ACTION_BOTTOM_Y` | `-10 px` | Margem inferior da `YBY Action Row` |
| `YBY_UI_RADIUS_PX` | `2 px` | Raio máximo flat industrial |

---

## 4. Componentes Obrigatórios (12 Componentes Reutilizáveis)

Implementados em `components/yby_ui/src/yby_ui_components.{h,c}`, `yby_ui_hud.c` e `yby_ui_screens.c`:

1. **`YBY Status Bar`**: barra superior fixa (`28 px`) com marca `YBY` à esquerda, `YBY Connection Indicator` ao centro, `YBY Battery Meter` à direita e divisor `1 px` em `#1A1D21`.
2. **`YBY Clock`**: componente dot-matrix `5×7` (`HH:MM`, `dot_size=6`, `dot_gap=2`, `char_gap=7`, pontos desligados em `#1A1D21`) centralizado, com atualização in-place sem realocação.
3. **`YBY Battery Meter`**: medidor flat segmentado de 4 blocos (`#FFFFFF` ativo, `#3A3F46` vazio, `#FF3B30` se `<= 15%` sem carga) + percentual mono (`+85%` em carga).
4. **`YBY Connection Indicator`**: ponto técnico (`6×6 px`) + rótulo mono (`BLE:LINK`, `BLE:PAIR`, `BLE:ADV`, `BLE:OFF`) diferenciando link autenticado, pareamento ativo, advertising e offline.
5. **`YBY Notification Card`**: cabeçalho mono `NOTIFICACAO`, título em `Montserrat 16`, corpo curto em `Montserrat 14` (`#8A8F98`) e `YBY Action Row`.
6. **`YBY Confirmation Sheet`**: cabeçalho `CONFIRMAR #<id>`, ação principal (`Montserrat 16`), alvo técnico (`UNSCII 8`), parâmetros (`Montserrat 14`) e `YBY Action Row` (`CANCELAR` / `CONFIRMAR`).
7. **`YBY Error Screen`**: cabeçalho crítico `#FF3B30`, bloco técnico `COD` + `COMP`, sugestão prática e ações `IGNORAR` / `REINICIAR` (`YBY_BTN_CRITICAL`).
8. **`YBY Boot Screen`**: marca `YBY WATCH CORE`, logo dot-matrix `YBY`, versão mono, resumo dos periféricos e status final (`READY` / `DEGRADED` / `ERROR`).
9. **`YBY Offline Banner`**: faixa flat compacta (`224×20 px`, borda `1 px` `#3A3F46`, fundo `#1A1D21`) exibindo estado offline e contagem da fila NVS (`OFFLINE // Q:N`) sem poluir a hierarquia.
10. **`YBY Focus Screen`**: cabeçalho `FOCUS // ATIVO`, contador `MM:SS` dot-matrix atualizado **in-place** (sem flicker/reconstrução a cada segundo), indicador `NOTIF: SILENCIADAS` e ação única `ENCERRAR`.
11. **`YBY Voice Overlay`** *(contrato passivo v0.1)*: cabeçalho `VOICE // PASSIVO`, indicador de estado (`LISTENING`, `PROCESSING`, `RESPONDING`, `VOICE ERROR`), texto de estado/transcrição parcial e botão `FECHAR`; **sem microfone/ASR/LLM/TTS ativos**.
12. **`YBY Action Row`**: barra inferior padronizada para 1 botão full-width (`224×48 px`) ou par secundário + principal (`108×48 px` cada, gap `8 px`, sempre `>= 44 px`), com estado `LV_STATE_PRESSED` monocromático.

---

## 5. Especificação Completa das 11 Telas Obrigatórias

### 1. Boot Screen (`YBY_UI_SCREEN_BOOT`)
- **Objetivo:** apresentar identidade YBY, versão do firmware e resultado do autodiagnóstico de boot.
- **Informação principal:** logo `YBY`, versão (`fw_version`), resumo de periféricos e status (`READY` / `DEGRADED` / `ERROR`).
- **Ações:** transição automática para `Home Screen` ou `Safe Mode Screen`.
- **Hierarquia visual:** metadata topo -> logo dot-matrix central -> versão mono -> divisor -> resumo body -> divisor -> status final.
- **Fontes:** Dot-matrix `5×7` (logo) + `UNSCII 8` (cabeçalho/versão/status) + `Montserrat 14` (resumo) — máx. 2 famílias built-in + display dot-matrix.
- **Cores:** `#000000` fundo, `#FFFFFF` logo/resumo/READY, `#8A8F98` cabeçalho/versão, `#1A1D21` divisores/pontos inativos, `#FF3B30` apenas se `is_error`.
- **Espaçamento:** topo `10 px`, logo `y=30`, versão `y=98`, divisores `y=118` e `y=198`, status `-14 px`.
- **Haptics:** `YBY_HAPTIC_BOOT_IDENTITY` no boot saudável; `YBY_HAPTIC_ERROR` em erro/Safe Mode.
- **Estado de erro:** status `ERROR` em `#FF3B30` e resumo do componente falho antes de encaminhar ao Safe Mode.
- **Estado offline:** normal (BLE ainda inicializando; sem dependência de link no boot).
- **Critério de aceite:** renderiza sem `lv_canvas`, exibe versão e status final corretos e transita automaticamente sem travar TWDT.

### 2. Home Screen (`YBY_UI_SCREEN_HOME`)
- **Objetivo:** superfície principal silenciosa de pulso para leitura imediata de hora, bateria, BLE e fila offline.
- **Informação principal:** `YBY Status Bar` (`YBY`, `Connection Indicator`, `Battery Meter`), `YBY Clock` (`HH:MM`), estado FSM / `YBY Offline Banner`.
- **Ações:** `STATUS` (principal) e `SILENCIAR` / `SILENCIO` (secundária/toggle).
- **Hierarquia visual:** status bar (`28 px`) -> relógio dot-matrix dominante -> faixa de estado/offline -> divisor -> `YBY Action Row`.
- **Fontes:** Dot-matrix `5×7` (`HH:MM`), `UNSCII 8` (status bar + FSM/offline), `Montserrat 14` (botões).
- **Cores:** `#000000` fundo, `#FFFFFF` relógio/primário, `#8A8F98` BLE inativo/FSM, `#3A3F46` segmentos vazios, `#1A1D21` divisores/banner/secundário, `#FF3B30` apenas bateria `<= 15%`.
- **Espaçamento:** status bar `y=0..28`, relógio `y=42..106`, faixa FSM/offline `y=118..140`, divisor `y=156`, botões `108×50 px` em `-12 px`.
- **Haptics:** `YBY_HAPTIC_CLICK` ao abrir Status ou alternar Silenciar.
- **Estado de erro:** bateria `<= 15%` acende o `YBY Battery Meter` em `#FF3B30`.
- **Estado offline:** exibe `YBY Offline Banner` com `OFFLINE // Q:N` quando `offline_count > 0` ou modo `OFFLINE`.
- **Critério de aceite:** todas as atualizações ocorrem in-place sem realocar objetos; alvos de toque `>= 50 px`; paleta estrita de 6 cores.

### 3. Status Screen (`YBY_UI_SCREEN_STATUS`)
- **Objetivo:** exibir diagnóstico operacional rápido (FSM, bateria, BLE SC/Bond, fila NVS e política de rádios `OFF`).
- **Informação principal:** resumo técnico estruturado do estado atual do sistema.
- **Ações:** `DIAG` (secundária) e `VOLTAR` (principal).
- **Hierarquia visual:** cabeçalho `STATUS // SISTEMA` -> divisor -> bloco de status -> `YBY Offline Banner` (se fila > 0 ou em texto) -> divisor -> `YBY Action Row`.
- **Fontes:** `UNSCII 8` (cabeçalho) + `Montserrat 14` (resumo/botões).
- **Cores:** `#000000` fundo, `#FFFFFF` conteúdo/primário, `#8A8F98` cabeçalho, `#1A1D21` divisores/secundário.
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, conteúdo `y=34..168`, divisor `y=174`, `YBY Action Row` `48 px` em `-10 px`.
- **Haptics:** `YBY_HAPTIC_CLICK` ao abrir/voltar ou entrar em Diagnóstico.
- **Estado de erro:** indica componentes degradados ou `PAIRING` falho no texto técnico.
- **Estado offline:** informa `BLE=OFFLINE` e contagem `Q=N` persistida em NVS.
- **Critério de aceite:** 2 ações claras `>= 48 px`, retorno limpo à Home sem use-after-free LVGL.

### 4. Notification Screen (`YBY_UI_SCREEN_NOTIFICATION`)
- **Objetivo:** exibir uma única notificação curta recebida via BLE ou alarme local com resposta imediata.
- **Informação principal:** título da origem e mensagem curta (`body`).
- **Ações:** ação secundária (`DESCARTAR`) e ação principal (`OK`).
- **Hierarquia visual:** cabeçalho mono `NOTIFICACAO` -> divisor -> título (`Montserrat 16`) -> corpo (`Montserrat 14`, `#8A8F98`) -> divisor -> `YBY Action Row`.
- **Fontes:** `UNSCII 8` (cabeçalho) + `Montserrat 16` (título) + `Montserrat 14` (corpo/botões).
- **Cores:** estritamente monocromática (`#000000`, `#FFFFFF`, `#8A8F98`, `#3A3F46`, `#1A1D21`).
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, título `y=36`, corpo `y=64`, divisor `y=174`, `YBY Action Row` `48 px` em `-10 px`.
- **Haptics:** `YBY_HAPTIC_DOUBLE_CLICK` na chegada (suprimido se modo silencioso ativo); `YBY_HAPTIC_CLICK` ao confirmar/descartar.
- **Estado de erro:** título ou rótulo vazio recebe fallback seguro (`YBY`, `OK`, `DESCARTAR`).
- **Estado offline:** suporta notificações locais (ex.: alarme NVS) sem depender de BLE.
- **Critério de aceite:** uma pergunta/mensagem por tela, 1 ação principal destacada, alvos `>= 48 px`.

### 5. Confirmation Screen (`YBY_UI_SCREEN_CONFIRMATION`)
- **Objetivo:** exigir autorização explícita do usuário antes de qualquer ação sensível MCP.
- **Informação principal:** `request_id`, ação solicitada (`action`), alvo (`target`) e parâmetros (`params`).
- **Ações:** `CANCELAR` (secundária) e `CONFIRMAR` (principal); **nunca** aprova automaticamente.
- **Hierarquia visual:** cabeçalho `CONFIRMAR #<id>` -> divisor -> ação (`Montserrat 16`) -> alvo (`UNSCII 8`) -> parâmetros (`Montserrat 14`) -> divisor -> `YBY Action Row`.
- **Fontes:** `UNSCII 8` (cabeçalho/alvo) + `Montserrat 16` (ação) + `Montserrat 14` (parâmetros/botões).
- **Cores:** `#000000` fundo, `#FFFFFF` cabeçalho/ação/parâmetros/CONFIRMAR, `#8A8F98` alvo, `#1A1D21` divisores/CANCELAR.
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, ação `y=34`, alvo `y=60`, parâmetros `y=76`, divisor `y=174`, `YBY Action Row` `48 px`.
- **Haptics:** `YBY_HAPTIC_DOUBLE_CLICK` ao solicitar confirmação; `YBY_HAPTIC_ACTION_DONE` ao confirmar; `YBY_HAPTIC_CLICK` ao cancelar.
- **Estado de erro:** nunca aprova em caso de falha de UI/timeout; rejeição explícita se necessário.
- **Estado offline:** se desconectar antes da resposta, não auto-aprova; resposta rejeitada ou enfileirada conforme política.
- **Critério de aceite:** resposta `APPROVED:<id>` ou `REJECTED:<id>` emitida exclusivamente por toque físico explícito.

### 6. Error Screen (`YBY_UI_SCREEN_ERROR`)
- **Objetivo:** comunicar falha crítica de forma clara com código, componente afetado e ação de recuperação.
- **Informação principal:** `code`, `component` e `suggestion`.
- **Ações:** `IGNORAR` (secundária) e `REINICIAR` (crítica `#FF3B30`).
- **Hierarquia visual:** cabeçalho `ERRO // CRITICO` (`#FF3B30`) -> divisor -> metadados `COD`/`COMP` (`UNSCII 8`) -> sugestão (`Montserrat 14`) -> divisor -> `YBY Action Row`.
- **Fontes:** `UNSCII 8` (cabeçalho/código/componente) + `Montserrat 14` (sugestão/botões).
- **Cores:** `#000000` fundo, `#FF3B30` cabeçalho e botão `REINICIAR`, `#FFFFFF` código/componente, `#8A8F98` sugestão.
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, meta `y=36`, sugestão `y=74`, divisor `y=174`, `YBY Action Row` `48 px`.
- **Haptics:** `YBY_HAPTIC_ERROR` (ou `YBY_HAPTIC_CRITICAL_ALERT` em alerta crítico), ignorando modo silencioso.
- **Estado de erro:** própria tela de erro com fallbacks seguros para campos vazios.
- **Estado offline:** funciona integralmente offline sem BLE.
- **Critério de aceite:** vermelho `#FF3B30` restrito ao alerta e ação crítica; ambas as ações `>= 48 px`.

### 7. Offline Screen (`YBY_UI_SCREEN_OFFLINE`)
- **Objetivo:** informar ausência de link BLE, volume na fila persistente NVS e última sincronização.
- **Informação principal:** `YBY Offline Banner`, contagem de eventos enfileirados, descartes explícitos e hora da última sync.
- **Ações:** `VOLTAR` (secundária) e `RECONECTAR` (principal, sem truncamento ambíguo).
- **Hierarquia visual:** cabeçalho `MODO // OFFLINE` -> divisor -> `YBY Offline Banner` -> detalhes NVS (`Montserrat 14`) -> divisor -> `YBY Action Row`.
- **Fontes:** `UNSCII 8` (cabeçalho/banner) + `Montserrat 14` (detalhes/botões).
- **Cores:** monocromática (`#000000`, `#FFFFFF`, `#8A8F98`, `#3A3F46`, `#1A1D21`).
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, banner `y=34`, detalhes `y=66`, divisor `y=174`, `YBY Action Row` `48 px`.
- **Haptics:** `YBY_HAPTIC_CLICK` ao acionar reconexão/pareamento ou voltar.
- **Estado de erro:** destaca `DESCARTES: N` explicitamente quando `dropped_count > 0` (sem perda silenciosa).
- **Estado offline:** estado primário desta tela; informa fila NVS preservada.
- **Critério de aceite:** rótulo de botão legível sem truncamento, exibe fila + descartes + última sync.

### 8. Focus Screen (`YBY_UI_SCREEN_FOCUS`)
- **Objetivo:** manter sessão de foco sem distrações com tempo restante em destaque e notificações silenciadas.
- **Informação principal:** contador `MM:SS` em dot-matrix grande e estado `NOTIF: SILENCIADAS`.
- **Ações:** ação única principal `ENCERRAR` (`224×48 px`).
- **Hierarquia visual:** cabeçalho `FOCUS // ATIVO` -> divisor -> contador dot-matrix central -> status de silêncio -> divisor -> `YBY Action Row` única.
- **Fontes:** Dot-matrix `5×7` (`MM:SS`), `UNSCII 8` (cabeçalho/silêncio), `Montserrat 14` (`ENCERRAR`).
- **Cores:** monocromática estrita (`#000000`, `#FFFFFF`, `#8A8F98`, `#1A1D21`).
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, contador `y=46..110`, silêncio `y=128`, divisor `y=174`, botão `224×48 px` em `-10 px`.
- **Haptics:** `YBY_HAPTIC_FOCUS` ao entrar em modo foco; `YBY_HAPTIC_ACTION_DONE` ao concluir/encerrar.
- **Estado de erro:** se `remaining_sec == 0`, exibe `00:00` de forma estável até encerramento pelo shell.
- **Estado offline:** funciona integralmente offline sem BLE.
- **Critério de aceite:** atualizações de 1 Hz alteram **apenas** texto/estado in-place sem recriar overlay nem perder toques em `ENCERRAR`.

### 9. Voice Overlay (`YBY_UI_SCREEN_VOICE_OVERLAY`) — *Passivo no Core v0.1*
- **Objetivo:** definir o contrato visual monocromático para fases futuras de voz **sem ativar microfone, ASR, LLM ou TTS** na v0.1.
- **Informação principal:** estado (`LISTENING` / `PROCESSING` / `RESPONDING` / `VOICE ERROR`), barra de estado dot-matrix/mono e transcrição parcial opcional.
- **Ações:** ação única `FECHAR` (`224×48 px`).
- **Hierarquia visual:** cabeçalho `VOICE // PASSIVO V0.1` -> divisor -> estado em destaque -> corpo/transcrição centralizada -> divisor -> `YBY Action Row` única.
- **Fontes:** `UNSCII 8` (cabeçalho/estado) + `Montserrat 14` (corpo/botão).
- **Cores:** `#000000` fundo, `#FFFFFF` estado ativo/texto, `#8A8F98` cabeçalho, `#FF3B30` apenas em `YBY_UI_VOICE_ERROR`.
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, estado `y=42`, corpo `y=74`, divisor `y=174`, botão `224×48 px` em `-10 px`.
- **Haptics:** `YBY_HAPTIC_CLICK` ao fechar; `YBY_HAPTIC_ERROR` se exibido em estado `VOICE_ERROR`.
- **Estado de erro:** `YBY_UI_VOICE_ERROR` exibe `VOICE ERROR` e `error_text` em `#FF3B30`.
- **Estado offline:** exibe mensagem explícita `MIC OFF POR POLITICA MVP` (ou erro offline quando acionado em fases futuras).
- **Critério de aceite:** zero dependência de driver de microfone/ASR/LLM/TTS; contrato pronto e compilável.

### 10. Safe Mode Screen (`YBY_UI_SCREEN_SAFE_MODE`)
- **Objetivo:** comunicar degradação controlada quando periférico crítico (PMU, IMU, BLE) falha no boot sem travar o sistema.
- **Informação principal:** status `SAFE MODE // ATIVO`, lista de componentes degradados e ação sugerida.
- **Ações:** ação única crítica `REINICIAR` (`224×48 px`, `YBY_BTN_CRITICAL`).
- **Hierarquia visual:** cabeçalho `SAFE MODE // ATIVO` (`#FF3B30`) -> divisor -> `DEGRADADO:` -> lista (`Montserrat 14`) -> sugestão (`#8A8F98`) -> divisor -> `YBY Action Row` crítica.
- **Fontes:** `UNSCII 8` (cabeçalho/rótulo) + `Montserrat 14` (lista/sugestão/botão).
- **Cores:** `#000000` fundo, `#FF3B30` cabeçalho e botão `REINICIAR`, `#FFFFFF` lista, `#8A8F98` sugestão.
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, rótulo `y=34`, lista `y=50`, sugestão `y=118`, divisor `y=174`, botão `224×48 px` em `-10 px`.
- **Haptics:** `YBY_HAPTIC_CRITICAL_ALERT` ao entrar em Safe Mode; `YBY_HAPTIC_CLICK` ao reiniciar.
- **Estado de erro:** exibe sempre fallback `PERIFERICO INDISPONIVEL` se lista vier vazia; em falha do próprio Display, opera headless via serial + háptico.
- **Estado offline:** totalmente funcional offline; deep sleep bloqueado se PMU falhar.
- **Critério de aceite:** não trava TWDT, preserva logs seriais e botão `REINICIAR` `>= 48 px`.

### 11. Diagnostic Screen (`YBY_UI_SCREEN_DIAGNOSTIC`)
- **Objetivo:** permitir execução e leitura visual dos 10 testes seguros de bancada diretamente no relógio.
- **Informação principal:** lista das 10 linhas (`display`, `touch`, `imu`, `rtc`, `haptic`, `battery`, `ble`, `offline`, `fsm`, `power`) com status `--`, `OK` ou `FAIL`.
- **Ações:** `VOLTAR` (secundária) e `EXECUTAR` / `RODANDO` (principal).
- **Hierarquia visual:** cabeçalho `DIAGNOSTICO // 10 TESTES` -> divisor -> grade 2 colunas × 5 linhas (`UNSCII 8`) -> divisor -> `YBY Action Row`.
- **Fontes:** `UNSCII 8` (cabeçalho e grade 10 itens) + `Montserrat 14` (botões).
- **Cores:** `#000000` fundo, `#FFFFFF` `OK`/cabeçalho, `#8A8F98` `--`, `#FF3B30` exclusivamente em `FAIL`.
- **Espaçamento:** cabeçalho `y=10`, divisor `y=26`, colunas `x=8` e `x=124`, passo vertical `26 px` (`y=34..138`), divisor `y=174`, `YBY Action Row` `48 px`.
- **Haptics:** `YBY_HAPTIC_CLICK` ao iniciar testes; `YBY_HAPTIC_ACTION_DONE` (tudo PASS) ou `YBY_HAPTIC_ERROR` (algum FAIL).
- **Estado de erro:** cada item `FAIL` aparece destacado em `#FF3B30`.
- **Estado offline:** testes locais rodam integralmente sem conexão BLE.
- **Critério de aceite:** exibe até 10 itens sem sobreposição e sem abreviações ilegíveis; botões `>= 48 px`.

---

## 6. Linguagem Háptica (DRV2605 Hardware Sequencer)

Todos os 7 padrões rodam no sequenciador interno `WAVESEQ1..WAVESEQ8` do **DRV2605** (`components/yby_hal/src/yby_hal_haptic_drv2605.c`), sem bloquear a CPU nem o TWDT:

| Evento | Enum (`yby_hal.h`) | Padrão Tátil |
|---|---|---|
| Toque confirmado | `YBY_HAPTIC_CLICK` | Click curto (efeito 1) |
| Notificação importante | `YBY_HAPTIC_DOUBLE_CLICK` | Dois pulsos curtos (`1 -> pausa -> 1`) |
| Alerta crítico | `YBY_HAPTIC_CRITICAL_ALERT` | Três pulsos fortes (`14 -> pausa -> 14 -> pausa -> 14`) |
| Ação concluída | `YBY_HAPTIC_ACTION_DONE` | Pulso longo suave (efeito 47) |
| Erro / falha crítica | `YBY_HAPTIC_ERROR` | Pulso longo forte (efeito 15) |
| Modo foco | `YBY_HAPTIC_FOCUS` | Pulso descendente (`70 -> 74`) |
| Boot concluído | `YBY_HAPTIC_BOOT_IDENTITY` | Padrão de identidade YBY (`1 -> pausa -> 10 -> pausa -> 47`) |
