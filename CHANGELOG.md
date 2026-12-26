# Changelog

## 4.0.0

- Add the Pulse Transformer with a byte-level BPE vocabulary, 512-token context and a row-quantized checkpoint. Retain the earlier GRU through `--compact`.
- Learn a personal output projection from eligible user text and corrections. Compare wider and narrower versions on future tokens and reset them with `/forget-patterns`.
- Add `/tokens` and `/probe` to inspect encoding and compare native inference with the training export. Keep neural replies separate from verified calculations, corrections and local quotations.
- Add a bounded Colab training pipeline with checked inputs, local snapshots, validation measurements and optional release after verification. See the [model card](docs/PULSE-4.md).

## 3.1.0

- Replace the external model bridge with a [resident character model](docs/PULSE-LM.md) trained from random weights. Keep generated text experimental and use local evidence first.
- Adjust output weights after eligible messages. Compare new and existing blocks on incoming characters and reset the private learner with `/forget-patterns`.
- Add `/lm`, `/score` and `/complete`. `/solve` now tries native calculations and evidence. `/generate` uses spelling constraints.

## 3.0.0

- Generate open-ended replies and review drafts with a separately installed local GGUF. Keep prompts on a private Unix socket and the compact core available with `--core`.
- Learn word transitions from ordinary turns, adapt the active context length and accept explicit corrections. Use `/reflect` to identify conflicting facts or a useful next step.
- Search, train and compile new reader architectures offline. The first experimental checkpoint has two additional layers and remains opt-in. See [results and limits](docs/PULSE-3.md).
- Keep the existing data directory and add tables without deleting earlier observations. Temporary sessions isolate saved learning.

## 2.5.0

- Add a shared sentence ranker, five specialist scoring heads, cross-sentence evidence pooling, a verifier and a 256-entry word table. Use `/why` to inspect the decision.
- Train locally with supervised error replay. Compare proposals against separate articles and keep the best accepted checkpoint. See the [controlled experiment](docs/READER.md) and [architecture review](docs/ARCHITECTURE-2.5.md).
- Add `/think` for comparisons with multi-step proofs, conflict detection and explicit uncertainty. No comparison premises enter saved memory.
- Restrict offline article matches for names and numbers. Validate new reader artifacts before compilation or Colab import.

## 2.1.0

- Select a supporting sentence from supplied text with `/read`. The embedded reader uses 1,928 bytes of weights and threshold data.
- Add `/wiki` and optional local retrieval from a 20,239-paragraph public index. Temporary mode excludes the index.
- Include the [model evaluation, training procedure and Google Colab MCP setup](docs/READER.md). Run native inference without a Google login.

## 2.0.1

- Fix clean terminal builds with Python 3.9, including the macOS Command Line Tools.
- Finish interrupted browser lesson deletions on reload before searching the archive.
- Retry temporary study download failures using the same pinned revision on a second host. Keep SHA-256 verification mandatory.
- Test interrupted deletion and download failure handling. Separate data, native, browser and mobile steps in GitHub Actions and update the test tools.

## 2.0.0

- Run the native terminal assistant with `pulse`. Install for one account with `make install`.
- Learn local facts, retain short-term context, show evidence, detect conflicts and ask about uncertain patterns.
- Track goals and ordered prerequisites. Save chat memory, labels and observations in owner-only local SQLite storage.
- Inspect samples and run the compact attention classifier without a browser. Use the Mac archive and optional bilingual Quran database offline.
- Include native integration tests, a latency benchmark and [design notes](docs/BRAIN.md).

## 1.5.0

- Inspect and teach examples of images, audio, text, code, raw bytes, bits and number sequences locally. See the [guide](docs/INSPECT.md).
- Classify short text formats with a 1,974-byte attention model and reproduce training using Node.
- Check device capabilities, run a C99 classifier from the terminal and connect a board-owned sensor driver.
- Ask for predictions in chat, review distance and uncertainty, and manage local labels.
- Improve research ranking when a relevant passage competes with partial title matches.
- Preserve existing chat and archive formats. Labels live in a separate browser store.

## 1.0.0

First open-source release of Pulse, previously developed as Mote.

- C99 chat, fixed-size learning engines, CLI and WebAssembly builds.
- A small trained character model and a local adaptive layer.
- Indexed research history, evidence links and optional Quran study packs.
- A macOS worker that checks each minute, with provider backoff and migration from Mote.
- An optional private sync host, incremental phone downloads, offline relaunch and portable snapshots.
- Reproducible data checks, contributor documentation, issue forms, pull request guidance and automated tests.
