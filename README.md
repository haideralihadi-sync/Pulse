![Pulse 4](docs/assets/pulse.svg)

# Pulse V4

[![Tests on main](https://github.com/haideralihadi-sync/Pulse/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/haideralihadi-sync/Pulse/actions/workflows/ci.yml)
[![Code license MIT](https://img.shields.io/badge/code-MIT-176448)](LICENSE)
[![Baseline v4.0.0](https://img.shields.io/badge/baseline-v4.0.0-12543d)](https://github.com/haideralihadi-sync/Pulse/tree/v4.0.0)

Pulse is an **offline terminal assistant for macOS and Linux**. It can calculate, reason over facts you teach it, compare items, quote a passage and learn your wording. The bundled Transformer was trained from scratch with its own tokenizer. Chat runs on your CPU without a model server, API key or internet connection.

**On `main`**, 8,000 additional GPU training steps and a new validation process improved direct generation from **6/12 to 9/12** on the original checks and from **7/64 to 48/64** on related exercises. The [original v4.0.0 release](https://github.com/haideralihadi-sync/Pulse/tree/v4.0.0) remains available for comparison.

> **Generation is experimental.** Pulse passed only 6/24 harder checks and missed every general-knowledge question in the two primary sets. Ordinary chat uses local evidence, tools and built-in replies. Use `/generate` to try the language model directly. It can invent facts, repeat a prompt or miss an instruction.

[Install](#install) · [Requirements](#requirements) · [Usage](#usage) · [Benchmarks](#benchmarks) · [Local learning and privacy](#local-learning-and-privacy) · [Model and training](#model-and-training) · [Contribute](#contribute)

## Install

- **macOS** — Install the Command Line Tools with `xcode-select --install` if needed.
- **Ubuntu 24.04** — Run `sudo apt install git build-essential libsqlite3-dev python3`.

Build the current V4 model from `main` and start an unsaved session.

```sh
git clone --depth 1 --branch main https://github.com/haideralihadi-sync/Pulse.git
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

The executable still reports `Pulse 4.0.0`. In chat, `/lm` identifies the updated model by **43,665,408 shared parameters** and **value residuals**. Run `~/.local/bin/pulse` for a persistent session, or `pulse` if `~/.local/bin` is on your `PATH`. The installer checks its receipt before replacing an existing executable.

## Requirements

| Resource | What to plan for |
| --- | --- |
| Platform | Tested locally on an Intel Mac and on Ubuntu 24.04 in [CI](.github/workflows/ci.yml). The native model format requires little-endian byte order and 32-bit floats. |
| Processor | A CPU is sufficient. macOS uses Accelerate for matrix operations. Linux uses portable C by default. No GPU is required for chat or personal learning. |
| Memory | Reserve **512 MiB of available RAM** for Pulse. The [Mac test](#cpu-performance) peaked at 224 MiB. The decoder expands the int8 weights to float32 in RAM. |
| Disk | Allow **300 MiB free** for the shallow clone, build and install. The Mac executable was **44.4 MB** including the **44.0 MB** checkpoint. Budget separately for developer tools, profiles and indexes. |
| Build | Git for cloning, Make, a C99 compiler and assembler, Python 3.9+ with its standard library, and SQLite 3.38+ development headers and library. |
| Run | The compiled executable and SQLite 3.38+ on the target OS. Chat needs no Python, PyTorch, Node.js, browser or cloud account. |

RAM and disk figures are planning estimates with headroom. Exact minimums are unknown. Native builds for Windows, phones and microcontrollers remain unverified.

## Usage

### See how Pulse gets an answer

Try the same calculation in two fresh sessions.

```sh
./build/pulse-terminal --temporary '/solve What is 125 + 87?'
./build/pulse-terminal --temporary '/generate What is 125 + 87?'
```

The tested build returned **212** with the calculator. The Transformer returned **100**, labeled `unverified`. In a chat, use `/why` after an answer to inspect its source. If Pulse lacks evidence, ordinary chat can ask for more context. Generated text cannot issue commands.

### Try a conversation

Start `./build/pulse-terminal --temporary` and enter these lines in order.

```text
Pip is a robin. A robin is a bird. A bird can fly.
Can Pip fly?
/why
Zara is older than Ana. Mina is younger than Ana. Who is oldest?
/why
Add 375 and 168.
double it
/read When did the library open? | The library opened in 1998. It has a green roof.
```

Pulse explains why Pip can fly, identifies Zara as the oldest, calculates **543**, doubles it to **1,086** and quotes the sentence containing **1998**.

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

Each case uses `/generate` in a fresh temporary session. Follow-up cases keep their first turn. Scoring uses accepted answers and ignores case, whitespace differences and trailing sentence punctuation. These are internal checks on one Mac. Some prompts follow training templates.

| Test | Original V4.0.0 | Current V4 | What it measures |
| --- | ---: | ---: | --- |
| Original checks | [6/12](models/experiments/v4/base.json) | [9/12](models/Pulse4-eval.json) | Copying, reading, missing information, ordering, arithmetic and facts |
| Additional checks | [7/64](models/experiments/v4/transfer-base.json) | [48/64](models/experiments/v4/transfer-final.json) | New names, operand pairs, reordered comparisons and two-turn recall |
| Harder checks | [0/24](models/experiments/v4/stress-base.json) | [6/24](models/experiments/v4/stress-final.json) | Larger numbers, longer chains and paraphrases, written after training |

The updated model solved both original arithmetic questions and both ordering questions. It lost one previously correct copy answer, changing “amber” to “violet”. It answered **0/10 general-knowledge questions** across the original and additional checks and **0/8 three-digit calculations** on the harder set. See the [task breakdown](docs/V4-CONTINUATION.md#results-on-this-mac) and [four unscored replies](models/Pulse4-eval.json) before drawing conclusions about chat quality.

### Tool-assisted answers

On the 16 harder questions supported by its calculator and comparison solver, `/solve` passed [16/16](models/experiments/v4/tools.json). The check also required `/why` to identify the calculator or show three supporting comparisons. Direct generation passed **2/16** on those same questions. The tool check excludes the eight paraphrased purchase questions.

### Passage reader

The separate [passage reader](docs/READER.md#development-results) made **7,597 correct decisions out of 11,873 (63.99%)** on the SQuAD 2.0 development split. Given the original paragraph, it selected a sentence containing an annotated answer 3,792 times and correctly declined 3,805 questions. This measures sentence selection and abstention.

### CPU performance

On an Intel Core i9-9880H Mac with 32 GiB RAM, five fresh processes took a median of **0.38 seconds** (0.36–0.39 seconds) and peaked at **224 MiB** of resident memory. The measured prompt used 17 context tokens. The model echoed it in 14 new tokens and applied a temporary learning update. This short response does not predict the time for a full-length reply.

Reproduce the checks from the repository root. The last command measures the Mac workload once.

```sh
python3 -B tools/v4/evaluate.py build/pulse-terminal --output build/direct.json
python3 -B tools/v4/transfer_eval.py build/pulse-terminal build/transfer.json
python3 -B tools/v4/transfer_eval.py build/pulse-terminal build/stress.json --stress
python3 -B tools/v4/tool_eval.py build/pulse-terminal build/tools.json
printf '%s\n' '/generate I have two hours to study. Help me make a plan.' '/why' | /usr/bin/time -l ./build/pulse-terminal --temporary
```

`pulse --bench` times an in-memory rule lookup only. For the passage benchmark, see [reader evaluation](docs/READER.md#reproduce-locally).

## Local learning and privacy

Pulse updates a small personal output layer after eligible messages. It learns from up to 96 tokens of user text per turn and from explicit corrections. Generated replies never become training labels. The learner compares predictions on later tokens before adding or removing a branch. It can use **one to four branches**. The shared Transformer weights, its 12 layers and the program code stay fixed during chat.

A guard compares personal predictions with the frozen model before updating. It can pause the personal layer when it hurts prediction and resume it after recovery. Use `/lm` to see its status. Switching checkpoints starts a separate personal layer. Other saved memories remain available.

In the [personalization test](models/Pulse4-eval.json), repeating “Zora is a copper kite.” 12 times reduced prediction loss on that sentence from **8.73 to 4.98 bits per token**. Active branches grew from one to three. Loss on an unrelated question rose from 4.10 to 4.16 bits per token. Familiar wording can become easier to predict while other predictions get worse. Pulse cannot autonomously redesign or retrain the shared Transformer during chat.

**Saved profiles are unencrypted.** Normal sessions store facts, corrections, tasks, word patterns and personal weights in `~/.pulse-v2/memory.db`. Set `PULSE_HOME` to a private directory you own (mode `0700`) to use another profile. Keep secrets out of chat and shell history.

- `/correct ANSWER` saves an answer for the last question. Review it with `/corrections`. Removing it with `/forget-correction ID` also resets personal neural weights.
- `/new` clears the current conversation context and keeps saved data.
- `/forget-patterns` resets personal neural weights and word patterns. Facts and corrections remain. Use `/facts` and `/forget ID` to manage individual facts.
- `--temporary` uses an isolated in-memory database and skips saved profiles, archives and optional indexes.

## Model and training

| Component | Current V4 |
| --- | --- |
| Decoder | 43,665,408 parameters, 12 layers, 8 attention heads, width 512, rotary positions, RMSNorm and SwiGLU |
| Tokenizer | Custom byte-level BPE with 12,288 entries |
| Context | 512 tokens shared by history, prompt and reply. `/shorter`, `/normal` and `/longer` reserve 32, 96 and 192 reply tokens. Older turns drop first. Long prompts can be truncated. |
| Value residuals | 5,632 learned coefficients let 11 later blocks reuse first-layer values at the same token. |
| Original training | 5,088 recovered L4 steps over 62,521,344 token positions, followed by 400 CPU refinement steps |
| Continued training | 8,000 steps on one NVIDIA L4 in Colab, 14,739,270 additional token positions and 6,924,463 supervised reply targets |
| Final weights | 75% of the trained update applied to the original weights, then quantized to int8 with per-row scales |
| Held-out loss | Reply loss fell from 2.595 to 2.568 nats per target. Overall loss rose from 3.009 to 3.067 on 128 held-out windows per stream. |

The trainer drew from 174,104 public and synthetic examples and adjusted practice toward weaker skills. Token counts include repeated examples. Turning off the new value connections after training left all 76 primary scored replies unchanged. The [comparison](models/experiments/v4/audit.json) shows no independent improvement from those connections.

See the [training and evaluation guide](docs/V4-CONTINUATION.md), [checkpoint record](models/Pulse4.json) and [original model card](docs/PULSE-4.md) for the data sources, selection rule, evaluation splits and optional training dependencies.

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
