# Pulse 4.0.0

> This page documents the original release. For the current development weights, native routing, benchmarks and reproduction steps, see the [V4 continuation](V4-CONTINUATION.md).

Pulse 4 is a small autoregressive language model and a local learning experiment. It starts with random weights and a vocabulary learned for this project. It uses no other model at inference. The training mix includes public human-written and machine-generated examples, including responses from other systems.

## Use the model

Build with `make terminal` and start `build/pulse-terminal --temporary` for an unsaved session. The executable contains the shared weights and the byte-pair encoding (BPE) table. It needs a little-endian host, system SQLite and the usual C libraries. macOS builds also use Accelerate for matrix operations. Linux builds include a portable C implementation. Neither Python nor a GPU is needed at run time.

```text
/model
/generate What makes a good friend?
/why
/new
/complete When the rain stopped,
/tokens Hello, world! 123
/probe
/lm
```

The default assistant combines the generator with the existing calculator, fact memory, reading tools and proofs. A correction or local passage can answer a question directly. A reply marked **unverified** comes from sampling the decoder. It may invent facts, repeat text or miss the point of a question. For a calculation, try `/solve What is 15% of 240?`. For a quotation, give `/read QUESTION | PASSAGE`. Use `/quran` with the optional verified reference pack for verse text.

The sampler reserves 32, 96 or 192 output tokens with `/shorter`, `/normal` or `/longer`. It retains whole recent generated turns while they fit. It drops old turns first and tells you when the prompt itself is shortened. `/new` clears conversation context. `/complete` bypasses the dialogue template. `/generate` requests a model answer, with exact saved corrections still taking priority. Generated text cannot invoke commands.

## What changes while you chat

Try these turns in a fresh temporary session. A lower score means the learner assigns a higher probability to the wording.

```text
/score Zora is a copper kite.
Zora is a copper kite.
Zora is a copper kite.
/score Zora is a copper kite.
/lm
/forget-patterns
/score Zora is a copper kite.
```

The steps below run entirely on the host CPU.

1. The decoder reads a message and produces the response with the current parameters. The user label at each position remains hidden from its predictor until after scoring.
2. Pulse learns up to 96 BPE targets from each eligible user message. `/correct ANSWER` stores a correction and trains on the answer conditioned on up to 240 tokens of the previous question. Scores, completions, unsupported commands, detected sensitive messages and model-generated replies supply no targets. Explicit generation and solve requests supply their user text.
3. Stochastic gradient descent updates both matrices in a personal output branch. Each branch projects 512 features to eight tanh units and maps those activations to vocabulary logits. A bounded residual limits the change to four logits per token. The shared Transformer stays fixed. Private parameters use approximately 0.82 to 1.64 MB, including a candidate when space permits.
4. The learner compares the active head with one additional branch and, when possible, with the newest branch removed. Each comparison uses the next observed token before updating any candidate on it. After at least four turns and 32 observations, it adds a branch when the gain exceeds 0.012 nats per token, or removes one when the simpler head wins by over 0.015. An inconclusive trial expires after 16 turns once enough tokens have been observed. The deployed head has one to four branches. This is bounded architecture selection. It cannot rewrite its own program or redesign the base Transformer.

The active head can still overfit, and a phrase becoming easier to predict does not prove improved reasoning. The compact GRU and word predictor retain their separate learning paths. `--compact` uses the smaller GRU for generation without loading the Transformer. `--core` disables neural learning and generation. Other native memory features continue in both modes.

Personal state is stored in the existing private SQLite database, keyed by checkpoint checksum. The database is unencrypted. It can contain explicit corrections, facts, word transitions and parameters influenced by your input. Avoid secrets. `--temporary` uses only an isolated in-memory database. `/forget-patterns` resets the personal neural models and word transitions. Remove facts and correction records separately with the commands in the [terminal manual](TERMINAL.md). Each build checks the weight and tokenizer fingerprints. A corrupted personal profile falls back to the compact path.

## Architecture and export

| Component | Setting |
| --- | --- |
| Architecture | 12 causal pre-normalized decoder blocks with RMSNorm, adjacent-pair rotary positions and SwiGLU |
| Width | 512, with eight heads of 64 and a feed-forward width of 1,344 |
| Vocabulary | 12,288 entries including 256 byte symbols and five reserved tokens |
| Window | 512 tokens, including prompt and reply |
| Shared parameters | 43,659,776 with tied input and output embeddings |
| Native checkpoint | 43,999,260 bytes, signed int8 per row with float32 scales and norm weights |
| Native BPE | 48,628 bytes, with token boundaries implemented in C |
| Training export | Float16 weights in the same matrix order, without optimizer state |

The [training model](../tools/v4/model.py) and the [native decoder](../src/terminal/transformer.c) share the matrix order. The executable expands rows into float32 working memory on demand. The shared parameters alone take about 175 MB in working memory. Allow additional space for key and value caches, scratch buffers, the mapped executable and the personal learner. `/probe` compares the same prefix in batch mode and incremental cache mode. The integration test compares these with a PyTorch reference computed after quantization.

## Measurements

The final Mac build scored **6 of 12** on the [direct-generation checks](../models/experiments/v4/base.json), unchanged from the recovered L4 checkpoint. Each test used the same sampler and a new temporary profile. Three copy prompts, one passage question, one ordering question and one unknown-answer prompt passed. Both arithmetic prompts and both general-knowledge prompts failed. The four open-ended samples include repetition, irrelevant responses and invented explanations. Some exercises resemble the training templates. The results do not establish conversational or reasoning ability on an independent benchmark.

| Checkpoint | Overall validation loss | Reply validation loss |
| --- | ---: | ---: |
| Random initialization | 9.463 | 9.439 |
| Recovered L4 export | 2.938 | 2.437 |
| Local refinement, int8 | 2.921 | 2.410 |

Loss is measured in nats per target token. On 128 separate test windows per stream the final model scored 3.009 overall and 2.595 on replies. These losses describe prediction of reference text. They cannot verify a factual claim.

The CPU completed 400 steps over 173,568 token positions, including 88,132 supervised reply targets. It updated 9,342,464 parameters. In an independent temporary profile, repeating one sentence 12 times reduced its score from 7.90 to 4.18 bits per token and increased active output branches from one to three. The score on an unrelated plant question worsened slightly, from 4.54 to 4.62. Personalization can interfere with other predictions.

See the [training record](../models/experiments/v4/release.json). Token counts include repeat presentations, prompt tokens and packed windows. They are not counts of distinct words, articles or facts. The trainer uses a wall-clock budget, so a different accelerator or a different order of source downloads can change both the mix and the result.

The initial A100 experiment lost its runtime before the final export could be recovered. The L4 run started again from random initialization. The monitor recorded 84,246,528 training positions before losing contact. Colab subsequently reported no active runtime. The last complete, verified L4 backup represents **5,088 steps and 62,521,344 token positions**. Only this checkpoint and its local descendants count toward the release. The earlier A100 experiment, later L4 updates and cloud reply-tuning stage are excluded.

The [offline refinement script](../tools/v4/refine.py) restores the signed int8 backup into float32, freezes the embedding table and first nine blocks, and updates the final three blocks and final normalization using only assistant labels from the checked seed. It compares candidates on the first 16 reply-validation windows. Quantized exports are evaluated across the full validation split and a separate set of later windows. The local float16 export cannot restore precision lost before the backup.

## Data and training method

The [source manifest](../tools/v4/shards.json) pins public Parquet inputs by repository revision, size and SHA-256. Fetching and tokenization overlap GPU training. The model begins with a small local seed, then draws shuffled windows, favoring unused windows before replay. During the first 78% of budget it predicts the next token across text and chats. The remaining stage uses chat windows with prompt and role labels masked. The optimizer is AdamW with warmup, cosine decay, mixed precision and gradient clipping. A checkpoint is selected by validation loss on reply tokens.

- [SmolTalk](https://huggingface.co/datasets/HuggingFaceTB/smoltalk) supplies everyday conversation, OpenHermes, instruction constraints, rewriting, mathematics, summaries and Magpie examples.
- Text sources include [FineWeb-Edu](https://huggingface.co/datasets/HuggingFaceFW/fineweb-edu), [FineMath](https://huggingface.co/datasets/HuggingFaceTB/finemath), [Essential-Web](https://huggingface.co/datasets/EssentialAI/essential-web-v1.0) and Cosmopedia from [SmolLM-Corpus](https://huggingface.co/datasets/HuggingFaceTB/smollm-corpus). The Python-Edu shard had metadata only and was skipped. Its replacement, SmolTalk Self-OSS-Instruct, arrived after the last recovered checkpoint. The manifest includes it for future runs. The released backbone excludes this replacement and The Stack v2. No gated data was requested.
- The CC and math subsets come from the [NVIDIA public pretraining sample](https://huggingface.co/datasets/nvidia/Nemotron-Pretraining-Dataset-sample) under a [separate training agreement](https://huggingface.co/datasets/nvidia/Nemotron-Pretraining-Dataset-sample/blob/main/LICENSE.md).
- The [earlier public sampler](../tools/lm_data.py) provides small additional samples, including Dolma, arXiv, OpenO1, UltraFeedback, Cascade and a community Kimi dataset. See the [source credits](PULSE-LM.md). The seed also includes [SQuAD 2.0](https://rajpurkar.github.io/SQuAD-explorer/) training examples, generated exercises and [hand-authored lessons](../tools/v4/identity.py) about the terminal.

The preparation stage assigns groups by a hash of the prompt or document, including a second prompt for short multi-turn greetings. It withholds groups whose hash is divisible by 101. The vocabulary is fitted on the training side. Validation uses the first 96 windows of each evaluation stream. The final test uses 128 later windows after a gap. Separate windows can still contain parts of related documents. Public corpora can have near-duplicates or benchmark overlap. These are internal language modeling checks, not independent certification.

## Rebuild and evaluate

The ordinary build uses the published export without contacting Colab. The cold-start exercise starts a fresh in-memory session per prompt. Its exact-match rubric permits minor punctuation and case differences. The open-ended examples are for inspection.

```sh
make terminal-check
python3 -B tools/v4/evaluate.py build/pulse-terminal --output build/v4-evaluation.json
```

Training is optional and can consume compute units. Review upstream data terms first. Use a separate Python environment with NumPy, Requests, PyArrow and Hugging Face Tokenizers. The published vocabulary used Tokenizers 0.23.3. To reproduce the seed, the public sample must match the SHA-256 in `tools/v4/corpus.py`. A changed upstream sample fails closed. Run from the repository root.

```sh
python3 -B tools/lm_data.py --include-nvidia-cc
python3 -B -c "import sys; sys.path.insert(0,'tools'); import train_reader; train_reader.dataset('train')"
python3 -B tools/v4/shards.py daily hermes constraints mathqa
python3 -B tools/v4/prepare.py
python3 -B tools/v4/identity.py
```

Inspect `build/v4/seed.json` and the inputs. The [Colab MCP runner](../tools/v4/colab.py) uses the [official Colab endpoint](https://developers.google.com/colab/api/reference/mcp) and [CLI login](READER.md). It needs the Colab API enabled on a quota project. The following command requests one eligible accelerator, limits the training loop to 1,740 seconds, and explicitly requests deletion of this new runtime after verified download. Provisioning, transfer, validation and release take additional time and can use allowance. Keep the host monitor connected until release is confirmed.

```sh
python3 -B tools/v4/colab.py start --project YOUR_PROJECT \
  --gpu A100 L4 T4 --use-allowance --include-nvidia-cc \
  --public-seed-sha256 REVIEWED_SHA256 --watch --release-after-verification
```

The monitor downloads snapshots into `build/v4/snapshot-STEP`. A remote runtime is temporary and can disappear. Resume monitoring with `watch --project YOUR_PROJECT --release-after-verification` on the same recorded job. Use `status` to inspect it, `fetch` for final files, and `release` for explicit cleanup after verification. The client refuses to delete a runtime with another session. The raw public data, Colab state, credentials, private profiles and full float16 checkpoint stay outside Git. No hosting or sync is required.

On macOS, prefix the monitored training command with `caffeinate -i` to prevent idle sleep while plugged in. Closing the lid, losing the network or losing the runtime can still interrupt downloads. A complete backup contains both `Pulse4.bin` and `report.json`. Partial directories are unusable. To run assistant tuning without another GPU, use the following command with your own verified snapshot and original seed.

```sh
python3 -B tools/v4/refine.py build/v4/snapshot-STEP --steps 400 --threads 6
```

The local `build/v4/refined/Pulse4.fp16` can be reopened with `tools/v4/restore.py` and the matching `report.json` in a PyTorch training environment. The published int8 checkpoint can also be imported with `python3 -B tools/v4/restore.py models/Pulse4.bin models/Pulse4.json`. Reopening the model restores parameters, without an optimizer or a training cursor.
