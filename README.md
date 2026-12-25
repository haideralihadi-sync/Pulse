![Pulse v1.5](docs/assets/pulse.svg)

# Pulse 1.5

[![Test](https://github.com/haideralihadi-sync/Pulse/actions/workflows/ci.yml/badge.svg)](https://github.com/haideralihadi-sync/Pulse/actions/workflows/ci.yml)
[![MIT](https://img.shields.io/badge/code-MIT-176448)](LICENSE)
[![Contributions](https://img.shields.io/badge/contributions-welcome-176448)](CONTRIBUTING.md)

Pulse is an offline-first learning assistant for your browser, terminal and small devices. Teach it a fact, correct a prediction, or look up an earlier lesson without sending the conversation to a server. The C99 core needs no heap. The browser adds a 7,632-byte character model, an adaptive layer, local search and optional web research.

[Run Pulse](#run-pulse) · [Self-host and sync](docs/SELF_HOSTING.md) · [Architecture](docs/ARCHITECTURE.md) · [Contribute](CONTRIBUTING.md) · [Changes](CHANGELOG.md)

## Try Pulse 1.5

[Download offline chat](https://github.com/haideralihadi-sync/Pulse/releases/download/v1.5.0/Pulse-Chat.html) and open it in a browser. Choose **Inspect** and paste `2, 4, 8, 16`. Try a small photo or a two-second sound, give the sample a label and compare another example. Ask `/device` for a local capability report.

The [inspection guide](docs/INSPECT.md) covers all seven formats, microphone controls, the C API and sensor example. The [research notes](docs/DESIGN.md) explain the attention model and its measured limits. The [portable release](https://github.com/haideralihadi-sync/Pulse/releases/tag/v1.5.0) includes the self-hosting files. No account or hosted service is required for local use.

## Run Pulse

With Make and a C99 compiler installed, run the following in a terminal.

```sh
git clone https://github.com/haideralihadi-sync/Pulse.git
cd Pulse
make chat
./build/pulse-chat personal.mchat
```

Try these messages in order.

```text
Pip is a bird. A bird can fly.
What can Pip do?
Ride 2 = 9. Ride 4 = 15. Ride 6 = 21.
What is Ride 10?
Why?
```

Pulse can connect the two statements about Pip and infer 33 for Ride 10. It learns from examples, so exceptions and conflicting evidence matter. Try correcting a prediction.

### Browser editions

Build with Python 3.9+ and Zig 0.13.0. Open the generated HTML directly in a browser with WebAssembly support. The compact edition builds without a corpus download.

| Edition | Build | Output and scope |
| --- | --- | --- |
| Chat | `make mini` | `dist/Pulse-Chat.html` · chat, math, research and archive |
| Pocket | `make data && make web` | `dist/Pulse-Pocket.html` · adds 6,236 numbered Arabic and English ayahs |
| Full | Same as Pocket | `dist/Pulse.html` · adds word study, practice and the learning studio |

If Zig is outside your PATH, add `ZIG=/path/to/zig` to the Make command. **Data download** contacts two pinned upstream repositories and checks every input against [the manifest](data/quran/manifest.json). Review the [third-party notices](NOTICE.md) before redistributing an edition. Generated study pages are excluded from Git.

### Research and offline phones

- **In a tab** · Select Learn, choose a topic or leave it blank, then start. This requires an internet connection. Use Browse to check the sources later.
- **On a Mac** · A [per-user worker](docs/BACKGROUND.md) can collect public lessons with all windows closed. It runs while you are signed in and the Mac is awake.
- **On an always-on host** · Use the [Node or Docker setup](docs/SELF_HOSTING.md). A phone can download lessons and reopen chat offline. The host can keep collecting while the phone and Mac are off. Hosting and sync require setup.

Search and lesson retrieval can return irrelevant or outdated material. The model has a small vocabulary and limited reasoning. It does not verify every claim. Browser memory, the host runtime, indexes and retained lessons use additional space.

## Find your way around

| Path | Responsibility |
| --- | --- |
| [src](src) and [include](include) | C99 implementations, CLI entry points and public headers |
| [web](web) | WebAssembly bridges, chat, study reader, search and local archive |
| [mac](mac) | macOS scheduling, loopback reader, installation and migration |
| [cloud](cloud) | Self-hosted collector, SQLite schema, sync and offline web app |
| [models](models) | Small weights, evaluation report and demo snapshots |
| [data](data) and [tools](tools) | Original study notes, provenance, ingestion, training and packaging |
| [examples](examples) and [tests](tests) | Embedded examples, reproducible fixtures and regression tests |
| [docs](docs) | [Chat](docs/CHAT.md), [study](docs/QURAN.md), [research](docs/RESEARCH.md) and [native builds](docs/NATIVE.md) |

## Contribute

Start with [the contributor guide](CONTRIBUTING.md). A small regression test, an example for a board you own, or a reproducible mobile issue is a useful first contribution. Please follow the [code of conduct](CODE_OF_CONDUCT.md) and the [private reporting guidance](SECURITY.md).

Original software is released under the [MIT License](LICENSE). Upstream datasets and reference works retain their own terms.
