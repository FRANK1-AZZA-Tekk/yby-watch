# yby-watch

Firmware canônico do wearable YBY (T-Watch S3 Plus). Cliente fino: status, vibração, confirmação, BLE — **sem** LLM/browser no relógio.

## Ecossistema

| Repo | Papel |
|---|---|
| [YBY](https://github.com/FRANK1-AZZA-Tekk/YBY) | Produto / ADRs |
| [yby-core](https://github.com/FRANK1-AZZA-Tekk/yby-core) | Compose + orch/HITL |
| [yby-seed](https://github.com/FRANK1-AZZA-Tekk/yby-seed) | CLI / safety / vault |
| **yby-watch** (este) | Firmware |
| [yby-seed-local](https://github.com/FRANK1-AZZA-Tekk/yby-seed-local) | Benchmarks |

Linhagem experimental: [docs/historical/frank-zer0-lessons.md](docs/historical/frank-zer0-lessons.md).

## Status

- `main`: estrutura base
- Firmware ESP-IDF / HAL / UI / BLE: ver PR aberto Watch Core v0.1

Não commitar segredos. Function over Form.
