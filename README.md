![Pulse 4](docs/assets/pulse.svg)

# Pulse 4.0.0 · Offline terminal assistant

[![Tests](https://github.com/haideralihadi-sync/Pulse/actions/workflows/ci.yml/badge.svg)](https://github.com/haideralihadi-sync/Pulse/actions/workflows/ci.yml)
[![MIT](https://img.shields.io/badge/code-MIT-176448)](LICENSE)

Pulse runs a 43.66 million parameter Transformer in a native terminal. It has its own tokenizer and was trained from random weights. It can generate text, select evidence from a passage, trace a short inference and learn from corrections. Your conversations update a personal prediction layer on your device. Generated answers are experimental and can be wrong, repetitive or incoherent.

[Pulse 4 training and results](docs/PULSE-4.md) · [Terminal manual](docs/TERMINAL.md) · [Compact model](docs/PULSE-LM.md) · [Reader architecture search](docs/PULSE-3.md) · [Reader and Colab training](docs/READER.md) · [Architecture](docs/ARCHITECTURE.md) · [Contribute](CONTRIBUTING.md) · [Changelog](CHANGELOG.md)

## Install

On macOS or Linux use a C99 compiler, Make, SQLite 3.38+ development files and Python 3.9+ for building. On macOS use the Command Line Tools. On Ubuntu 24.04 the packages are `build-essential libsqlite3-dev python3`.

```sh
git clone https://github.com/haideralihadi-sync/Pulse.git
cd Pulse
make terminal-test
make install
~/.local/bin/pulse
```

If `~/.local/bin` is on your PATH, type `pulse` from any directory. Use `pulse --temporary` to try it without saving. Try these lines in the same conversation.

```text
Pip is a robin. A robin is a bird. A bird can fly.
Can Pip fly?
Why?
Pip cannot fly.
Can Pip fly?
/series 2 4 8 16
/goal share a build
/needs share a build <- run tests
/next
```

The second answer uses the direct exception. Change the facts with `/facts` and `/forget ID`. Use `/help` for all commands. For the optional Quran pack, run `make data && make terminal-study` once and ask `/quran 2:153`. Study data has [separate terms](NOTICE.md).

## Talk and learn offline

```text
/model
I am building a solar garden.
Suggest one practical experiment for my project.
/solve What is 15% of 240?
/why
/learning
```

Use `/generate TEXT` to try the Transformer, `/complete TEXT` to continue a passage and `/new` to start a fresh context. Try `/lm` to inspect changes in your personal weights or `/score TEXT` to measure prediction loss without learning the phrase. `/forget-patterns` resets the learned layers and word transitions. Saved corrections are managed separately through `/corrections`.

The executable includes a 44 MB checkpoint and a 48.6 KB tokenizer. It runs locally without a server, network or other AI model. Use `pulse --compact` for the earlier character generator or `pulse --core` for the offline tools alone. See [training, evaluation and privacy](docs/PULSE-4.md).

## Compare several statements

Use `/think` to check a chain of comparisons without adding facts to memory. In the same session, ask `/why` to inspect the supporting statements.

```text
/think Who is the tallest? | Mira is taller than Jo. Leo is shorter than Jo.
/why
```

Pulse identifies Mira and shows the two comparisons that establish the answer. When two items cannot be ordered, it says so. The [terminal manual](docs/TERMINAL.md) lists supported relations.

## Read a passage offline

Pulse includes a 17,952-byte base reader with five specialist heads, a verifier and a learned word table. Try a question and a passage in one turn.

```sh
pulse --temporary '/read When did the library open? | The library opened in 1998. It has a green roof.'
```

For a separate public index, run `make terminal-reader` once and try `pulse '/wiki What is the capital of France?'`. The 31 MiB index contains historical Wikipedia excerpts. Review the [evaluation and limitations](docs/READER.md) before relying on a match. The optional Colab client is for training only.

## Improve the reader

Pulse 3 can grow and train new verifier layers. Run `make evolve` with cached training inputs and NumPy. The shipped experiment added two layers. It improved selection accuracy but lost nine correct decisions on the broader development set, so it is available with `pulse --evolved`. [Read the experiment and limitations](docs/PULSE-3.md).

The [architecture review](docs/ARCHITECTURE-2.5.md) explains what we learned from open-weight models. During training, Pulse finds its own errors against labeled examples, tries updates and retains the checkpoint that passes a separate evaluation. The training loop improved correct sentence selections or rejections from 61.55% to 63.99% on SQuAD 2.0 development questions with the original passage supplied. Follow the [training guide](docs/READER.md) to run `make improve-reader` with NumPy. It writes a local candidate without changing your installation.

The reader, rules and language model solve different tasks. Generated text can contain errors. Local memory is unencrypted. Use `pulse --temporary` for an isolated session. The optional, independently installed research worker has its own [controls](docs/BACKGROUND.md).

## Earlier browser and embedded tools

Build offline chat with `make mini` and open `dist/Pulse-Chat.html` in a browser. Choose **Inspect** and paste `2, 4, 8, 16`. Try a small photo or a two-second sound, give the sample a label and compare another example. Ask `/device` for a local capability report.

The [inspection guide](docs/INSPECT.md) covers all seven formats, microphone controls, the C API and sensor example. The [research notes](docs/DESIGN.md) explain the attention model and its measured limits. The repository includes the self-hosting files. No account or hosted service is required for local use.

## Standalone C chat library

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

If Zig is outside your PATH, add `ZIG=/path/to/zig` to the Make command. **Data download** fetches pinned revisions from GitHub and retries temporary outages through jsDelivr. Both paths require the SHA-256 checksums in [the manifest](data/quran/manifest.json). Review the [third-party notices](NOTICE.md) before redistributing an edition. Generated study pages are excluded from Git.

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
