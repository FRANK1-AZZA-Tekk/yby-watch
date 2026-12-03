# U0 — Mapa de telas do wearable

Complementa [../design-system.md](../design-system.md) com inventário operacional ligado aos enums reais.

Fonte: `components/yby_ui/include/yby_ui.h` (`yby_ui_screen_t`, `yby_ui_action_t`).

---

## Telas (11)

| Enum | Conteúdo principal | Actions |
|---|---|---|
| `YBY_UI_SCREEN_BOOT` | Logo YBY, fw, diagnóstico | auto-advance |
| `YBY_UI_SCREEN_HOME` | Dot-matrix HH:MM, HUD, action row | `STATUS`, `TOGGLE_SILENT` |
| `YBY_UI_SCREEN_STATUS` | Card resumo | `RETURN_HOME` |
| `YBY_UI_SCREEN_NOTIFICATION` | Título + corpo | `NOTIF_PRIMARY`, `NOTIF_DISMISS` |
| `YBY_UI_SCREEN_CONFIRMATION` | HITL request_id / ação / alvo | `CONFIRM_APPROVE`, `CONFIRM_REJECT` |
| `YBY_UI_SCREEN_ERROR` | COD / COMP / sugestão | `ERROR_DISMISS`, `ERROR_REBOOT` |
| `YBY_UI_SCREEN_OFFLINE` | Fila NVS | `OFFLINE_RETRY`, `RETURN_HOME` |
| `YBY_UI_SCREEN_FOCUS` | Timer MM:SS | `FOCUS_END` |
| `YBY_UI_SCREEN_VOICE_OVERLAY` | Estado passivo voz | fechar / home |
| `YBY_UI_SCREEN_SAFE_MODE` | Degradados | `SAFE_MODE_REBOOT` |
| `YBY_UI_SCREEN_DIAGNOSTIC` | Lista itens PASS/FAIL | `DIAG_RUN`, `RETURN_HOME`, `OPEN_DIAG` |

## Tokens (resumo)

Ver inventário completo no seed `docs/ui/U0-token-inventory.md` e macros em `yby_ui_theme.h`:

`BG #000000` · `FG #FFFFFF` · `MUTED #8A8F98` · `DIM #3A3F46` · `LINE #1A1D21` · `CRITICAL #FF3B30`

Touch mínimo: **44 px**. Radius máximo: **2 px**.

## Cockpit (fora deste firmware)

API no `yby-seed`: `GET/POST /api/v1/cockpit/*`. Sem UI web neste repo.
