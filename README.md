![Pulse 4](docs/assets/pulse.svg)

# Pulse 4.0.0

[![Tests on main](https://github.com/haideralihadi-sync/Pulse/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/haideralihadi-sync/Pulse/actions/workflows/ci.yml)
[![Code license MIT](https://img.shields.io/badge/code-MIT-176448)](LICENSE)
[![Version 4.0.0](https://img.shields.io/badge/version-4.0.0-12543d)](https://github.com/haideralihadi-sync/Pulse/tree/v4.0.0)

Pulse is an **offline terminal assistant for macOS and Linux**. It combines a Transformer trained from scratch with a calculator, a passage reader and local memory. The model has 43.66 million parameters and adapts to your wording on your CPU. Chat requires no model server, API key or internet connection.

> **Experimental generation.** The model passed [6 of 12 direct-answer checks](models/Pulse4-eval.json). It copied all three short phrases but missed all four arithmetic and general-knowledge questions. Verify important answers against a calculation or a source.

[Install](#install) · [Requirements](#requirements) · [Usage](#usage) · [Benchmarks](#benchmarks) · [Local learning and privacy](#local-learning-and-privacy) · [Model and training](#model-and-training) · [Contribute](#contribute)

## Install

- **macOS** — Install the Command Line Tools with `xcode-select --install` if needed.
- **Ubuntu 24.04** — Run `sudo apt install git build-essential libsqlite3-dev python3`.

Build the tagged release and start an unsaved session.

```sh
git clone --depth 1 --branch v4.0.0 https://github.com/haideralihadi-sync/Pulse.git
cd Pulse
make terminal
./build/pulse-terminal --temporary
```

Type `/help` for commands and `/quit` to return to your shell. The build verifies the bundled weights and tokenizer. You can work offline once you have the source and build tools.

To test and install for your user account, run these optional steps from the repository root.

```sh
make terminal-test
make install
~/.local/bin/pulse --version
```

Expect `Pulse 4.0.0`. Run `~/.local/bin/pulse` for a persistent session, or `pulse` if `~/.local/bin` is on your `PATH`. The installer checks its receipt before replacing an existing executable.

## Requirements

| Resource | What to plan for |
| --- | --- |
| Platform | Tested locally on an Intel Mac and on Ubuntu 24.04 in [CI](.github/workflows/ci.yml). The native model format requires little-endian byte order and 32-bit floats. |
| Processor | A CPU is sufficient. macOS uses Accelerate for matrix operations. Linux uses portable C by default. No GPU is required for chat or personal learning. |
| Memory | Reserve **512 MiB of available RAM** for Pulse. The [Mac test](#cpu-performance) peaked at 227 MiB. The decoder expands the int8 weights to float32 in RAM. |
| Disk | Allow **300 MiB free** for the shallow clone, build and install. The Mac executable was **44.4 MB** including the **44.0 MB** checkpoint. Budget separately for developer tools, profiles and indexes. |
| Build | Git for cloning, Make, a C99 compiler and assembler, Python 3.9+ with its standard library, and SQLite 3.38+ development headers and library. |
| Run | The compiled executable and SQLite 3.38+ on the target OS. Chat needs no Python, PyTorch, Node.js, browser or cloud account. |

RAM and disk figures are planning estimates with headroom. Exact minimums are unknown. Native builds for Windows, phones and microcontrollers remain unverified.

## Usage

### Two ways to answer the same question

Try these in your shell with a fresh profile for each request.

```sh
./build/pulse-terminal --temporary '/solve What is 19 + 25?'
./build/pulse-terminal --temporary '/generate What is 19 + 25?'
```

On the tested build, `/solve` used the calculator and returned **44**. The Transformer returned **19**, labeled `unverified`. When no tool can answer, `/solve` can fall back to generation. In a chat, use `/why` to inspect the previous answer.

### Try a conversation

Start `./build/pulse-terminal --temporary` and enter these lines in order.

```text
Pip is a robin. A robin is a bird. A bird can fly.
Can Pip fly?
/why
/think Who is the tallest? | Mira is taller than Jo. Leo is shorter than Jo.
/read When did the library open? | The library opened in 1998. It has a green roof.
```

Pulse traces the facts about Pip, identifies Mira as tallest and quotes the sentence containing **1998**.

| To do this | Use |
| --- | --- |
| Inspect the active engine and learning statistics | `/model`, `/lm`, `/learning` |
| Generate a reply or continue a prefix | `/generate REQUEST`, `/complete PREFIX` |
| Inspect tokens or score a phrase without training on it | `/tokens TEXT`, `/score TEXT` |
| Track prerequisites | `/goal publish`, then `/needs publish <- verify` and `/next` |
| Inspect a pattern or classify a small local file | `/series 2 4 8 16`, `/bits 0101`, `/inspect FILE` |

The [inspector](docs/TERMINAL.md#inspect-and-teach) compares features of labeled samples up to 4 MiB. It can examine the first two seconds of a PCM WAV file and, on macOS, compare images. It cannot transcribe speech, describe arbitrary scenes or execute code.

**Lower-memory modes** use the same executable. Start with `--compact` for the earlier [character GRU](docs/PULSE-LM.md) or `--core` to disable neural generation and neural weight updates. Both retain other memory features. Add `--temporary` to isolate a session.

## Benchmarks

### Direct generation

The [evaluation](tools/v4/evaluate.py) calls `/generate` in a fresh temporary session for each prompt. It compares replies with accepted answers, ignoring case, whitespace differences and trailing periods, question marks and exclamation marks.

| Task | Passed |
| --- | ---: |
| Copy a short phrase | 3 / 3 |
| Answer from a short passage | 1 / 2 |
| Recognize missing information | 1 / 1 |
| Order three people by height | 1 / 2 |
| Arithmetic | 0 / 2 |
| General knowledge | 0 / 2 |
| **Total** | **6 / 12** |

Some prompts resemble training exercises. This small check cannot estimate general chat accuracy. Four [unscored open-ended samples](models/Pulse4-eval.json) show repetition, invented claims and missed instructions.

### Passage reader

The separate [passage reader](docs/READER.md#development-results) made **7,597 correct decisions out of 11,873 (63.99%)** on the SQuAD 2.0 development split. Given the original paragraph, it selected a sentence containing an annotated answer 3,792 times and correctly declined 3,805 questions. This measures sentence selection and abstention.

### CPU performance

On an Intel Core i9-9880H Mac with 32 GiB RAM, the **median time was 1.28 seconds** across five runs (1.27–1.43 seconds). Each run started a new process, read 17 context tokens, generated 96 tokens and applied a temporary learning update. Peak resident memory reached **227 MiB**. Speed varies by CPU, build and prompt.

Run the generation checks from the repository root. The second command reproduces the timing workload on macOS.

```sh
python3 -B tools/v4/evaluate.py build/pulse-terminal --output build/v4-evaluation.json
/usr/bin/time -l ./build/pulse-terminal --temporary '/generate I have two hours to study. Help me make a plan.'
```

`pulse --bench` times an in-memory rule lookup only. For the passage benchmark, see [reader evaluation](docs/READER.md#reproduce-locally).

## Local learning and privacy

Pulse updates a small personal output layer after eligible messages. It learns from up to 96 tokens of user text per turn and from explicit corrections. Generated replies never become training labels. The learner compares predictions on later tokens before adding or removing a branch. It can use **one to four branches**. The shared Transformer weights, its 12 layers and the program code stay fixed during chat.

In the [personalization test](models/Pulse4-eval.json), repeating `Zora is a copper kite.` 12 times reduced prediction loss on that sentence from **7.90 to 4.18 bits per token**. Active branches grew from one to three. Loss on an unrelated question rose from 4.54 to 4.62 bits per token. Learning familiar wording can interfere with other predictions.

**Saved profiles are unencrypted.** Normal sessions store facts, corrections, tasks, word patterns and personal weights in `~/.pulse-v2/memory.db`. Set `PULSE_HOME` to a private directory you own (mode `0700`) to use another profile. Keep secrets out of chat and shell history.

- `/correct ANSWER` saves an answer for the last question. Review it with `/corrections`. Removing it with `/forget-correction ID` also resets personal neural weights.
- `/new` clears the current conversation context and keeps saved data.
- `/forget-patterns` resets personal neural weights and word patterns. Facts and corrections remain. Use `/facts` and `/forget ID` to manage individual facts.
- `--temporary` uses an isolated in-memory database and skips saved profiles, archives and optional indexes.

## Model and training

| Component | V4.0.0 |
| --- | --- |
| Decoder | 43,659,776 parameters, 12 layers, 8 attention heads, width 512, rotary positions, RMSNorm and SwiGLU |
| Tokenizer | Custom byte-level BPE with 12,288 entries |
| Context | 512 tokens shared by history, prompt and reply. `/shorter`, `/normal` and `/longer` reserve 32, 96 and 192 reply tokens. Older turns drop first. Long prompts can be truncated. |
| GPU pretraining | 5,088 steps on an NVIDIA L4 in Colab, covering 62,521,344 token positions in the recovered checkpoint |
| CPU refinement | 400 steps on the last three blocks and final normalization, with 173,568 positions and 88,132 supervised reply targets |
| Test loss | 3.009 overall and 2.595 on replies, in nats per target token on 128 held-out windows per stream |

Pulse started from random weights and learned its own vocabulary. The mix includes public text, conversations, math, reading exercises and synthetic examples. Counts include repeats. The [training report](models/Pulse4.json) covers the last verified L4 checkpoint and local refinement. Later GPU updates were lost when the runtime became unavailable.

See the [model card and training guide](docs/PULSE-4.md) for data provenance, evaluation splits, Python dependencies, optional Colab GPU training and offline CPU refinement.

## Optional data and other editions

Run these setup commands from the repository root. Missing datasets require internet access during setup. Use a persistent session for the resulting indexes.

| Feature | Setup | Try |
| --- | --- | --- |
| [Quran lookup](docs/QURAN.md) | `make data && make terminal-study` | `/quran 2:153` retrieves Arabic and Pickthall’s English translation from 6,236 indexed verses. |
| [Historical Wikipedia excerpts](docs/READER.md) | `make terminal-reader` with SQLite FTS5 | `/wiki What is the capital of France?` searches 20,239 local paragraphs. |

The terminal does not browse the web. `/search TOPIC` reads an existing local archive. The [Mac collector](docs/BACKGROUND.md) and [self-hosted sync service](docs/SELF_HOSTING.md) require separate setup.

The earlier [C chat library](include/pulse_chat.h) and [browser editions](docs/CHAT.md) use different engines. Run `make chat` for the standalone C client or `make mini` for `dist/Pulse-Chat.html` (requires Zig 0.13.0). See the [terminal manual](docs/TERMINAL.md) for the V4 command reference.

## Contribute

For development, clone the [main branch](https://github.com/haideralihadi-sync/Pulse) and follow the [contributor guide](CONTRIBUTING.md). Start with the [native terminal](src/terminal), [training code](tools/v4), [tests](tests) or [architecture overview](docs/ARCHITECTURE.md). See the [changelog](CHANGELOG.md), [code of conduct](CODE_OF_CONDUCT.md) and [security policy](SECURITY.md).

Original software is available under the [MIT License](LICENSE). Datasets, reference texts and other third-party material have [separate terms](NOTICE.md).
