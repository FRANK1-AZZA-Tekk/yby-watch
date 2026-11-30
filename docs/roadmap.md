# Roadmap Técnico — YBY Watch

A evolução do firmware do **YBY Watch** segue entregas incrementais orientadas por validação em hardware real. Nenhuma fase avança sem atender os critérios da fase anterior.

---

## P0 — Diagnóstico e Baseline (`YBY Watch Core v0.1` — Fase Atual)

**Objetivo:** estabelecer base ESP-IDF + FreeRTOS + LVGL 9 modular, compilável, segura e mensurável no LilyGO T-Watch S3 Plus (SX1262).

- Estrutura de componentes isolados (`yby_hal`, `yby_power`, `yby_sense`, `yby_ui`, `yby_shell`, `yby_offline`).
- Boot com diagnóstico dos 10 periféricos (`OK` / `FAIL` / `UNAVAILABLE` / `DISABLED_BY_POLICY`).
- LoRa (`ALDO4`), GNSS (`BLDO1` + `DC3`), Wi-Fi e microfone contínuo mantidos desligados por padrão.
- HUD inicial LVGL 9: hora, bateria, status BLE, status do sistema, botões "Status" e "Silenciar" (>= 44 px, alto contraste).
- Touch FT6336U, PMU AXP2101 (carga `<= 125 mA`), IMU BMA423 (levantar pulso + debounce), háptico DRV2605 e RTC PCF8563.
- BLE-first (NimBLE) com Xiaomi 12, notificações, tela de confirmação para ações sensíveis e telemetria básica.
- Fila offline persistente em NVS com limite e política de descarte explícita (sem perda silenciosa).
- Medição real de consumo em bancada para todos os modos (`docs/power-budget.md`).

---

## P1 — YBY Reflex (Ergonomia, Confiabilidade e Autonomia)

**Objetivo:** transformar o relógio em um reflexo corporal instantâneo e previsível no uso diário.

- Calibração fina dos limiares do BMA423 (reduzir falsos positivos de levantar pulso e ajustar sensibilidade de duplo toque e virar pulso).
- Ajuste de parâmetros de conexão BLE (intervalos de conexão, `slave latency`, reconexão rápida sem pico de consumo).
- Padrões hápticos distintos no DRV2605 (notificação comum, alerta urgente, confirmação aceita/rejeitada, bateria crítica).
- Alarmes locais autônomos por interrupção do RTC PCF8563 (GPIO17) mesmo em `SLEEP`.
- Otimização de autonomia guiada exclusivamente pelos dados coletados na baseline P0.

---

## P2 — YBY Link (Protocolo Estruturado com Xiaomi 12 e `yby-core`)

**Objetivo:** consolidar o contrato versionado entre relógio -> smartphone (Xiaomi 12) -> `yby-core`.

- Protocolo compacto binário/CBOR sobre BLE GATT com versionamento de schema e idempotência por ID de evento.
- Sincronização bidirecional resiliente da fila `yby_offline` com ACK explícito antes da remoção local.
- Fluxo auditável de confirmação de ferramentas MCP sensíveis (nonce, expiração curta, aprovação/rejeição explícita por toque).
- Sincronização automática de horário (RTC PCF8563) e política de modo silencioso com o telefone.

---

## P3 — YBY Voice (Captura Push-to-Talk Sob Demanda)

**Objetivo:** adicionar entrada de voz estritamente sob demanda (push-to-talk), mantendo ASR/LLM/TTS fora do relógio.

- Ativação do microfone PDM (SPM1423HM4H-B) **somente** durante ação explícita do usuário (nunca por gesto passivo ou escuta contínua).
- Captura curta em buffer limitado e envio para processamento no smartphone/`yby-core`.
- Feedback curto por tom/áudio opcional via MAX98357A quando fora do modo silencioso.
- Indicador visual claro na HUD sempre que o microfone estiver ativo.

---

## P4 — YBY Sense (Contexto Corporal e Energia Adaptativa)

**Objetivo:** ampliar inteligência sensorial leve e determinística no pulso.

- Classificação local de estados de atividade, sedentarismo e janela de sono com base no BMA423.
- Regras determinísticas offline em `yby_offline` (ex.: silenciar automaticamente em sono detectado, alertas locais de bateria baixa).
- GNSS sob demanda explícita (habilitando `BLDO1` ou `DC3` validado em bancada apenas durante sessão específica e desligando ao término).

---

## P5 — YBY Mesh (LoRa SX1262 Opcional e Offline Extremo)

**Objetivo:** habilitar o rádio sub-GHz SX1262 somente após maturidade completa de energia, segurança e protocolos das fases P0–P4.

- Ativação controlada do trilho `ALDO4` e driver SPI dedicado do SX1262.
- Mensagens curtas de emergência / beacons criptografados em cenário sem celular e sem rede.
- Limite rígido de duty-cycle e orçamento energético para não degradar autonomia base.
