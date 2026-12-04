# Transporte Watch ↔ Hub

> Alinha o firmware ao contrato hub-side em
> [yby-seed `docs/WATCH_CONTRACTS.md`](https://github.com/FRANK1-AZZA-Tekk/yby-seed/blob/main/docs/WATCH_CONTRACTS.md)
> **sem** alterar o binário nesta onda (P0 docs).

## Decisão

| Camada | Estado |
|---|---|
| **Contrato de payloads / tópicos (SoT)** | Seed §2 MQTT (`yby/nodes/twatch/*`, `yby/audio/state`) + schemas Pydantic |
| **Transporte firmware atual (MVP)** | BLE-first (LE SC + bonding, fila offline NVS, time sync) |
| **Alvo 1A** | Wi‑Fi STA + MQTT no PC Hub (`1883`); BLE deixa de ser o path principal |

## Accent / UI

- Paleta de produto = U0 (`YBY_HEX_*`). Sem Zero green `#00FF66`.
- Comandos hub: preferir accent U0; valores Zero no schema seed são **legado de leitura**.

## O que este doc **não** autoriza

- Flash / implementação MQTT/Wi‑Fi no ESP32 sem fatia + HITL (S1/S3).
- Expor broker MQTT na internet.
- Glass / roxo / glow no device.

## Próxima fatia (fora do P0)

1. Bridge hub BLE ↔ normalização para schemas MQTT do seed.
2. Cliente esp-mqtt no watch (stack/TLS/heap medidos).
3. Indicador de conexão: rótulos `MQTT:*` além de `BLE:*` quando o path 1A existir.
