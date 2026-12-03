# Lições históricas — FRANK_ZER0 → yby-watch

O firmware canônico do T-Watch S3 Plus vive neste repositório (**yby-watch**), não em FRANK_ZER0.

## Referência de linhagem (somente leitura)

- Repo legado: https://github.com/FRANK1-AZZA-Tekk/FRANK_ZER0
- Tip SHA documentado em FRANK_ZER0 `ARCHIVE.md`: `adac4a400c4a3b4794fe2f5b56f576665bf68036`
- Código experimental: `esp32/` naquele commit (Arduino/ESPHome). **Não** copiar como SoT.

## O que aproveitar como lição (docs)

- Energia / sleep / BLE-first como requisitos de produto
- Wearable = cliente fino (sem LLM no relógio) — alinhado a yby-core ADR 0006
- UI/HUD minimalista; HITL no dispositivo

## O que NÃO migrar

- Compose / backend TS / Railway deploy
- Senhas Wi-Fi embutidas em sketches
- Stack voz cloud (Groq/Gemini) como padrão privado

## Estado deste repo

- `main` inicia vazio (estrutura + `test/`)
- Firmware completo: PR #1 (`cursor/yby-watch-core-v01-*`) — merge manual após review
