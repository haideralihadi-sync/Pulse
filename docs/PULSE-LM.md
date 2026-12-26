# Pulse 3.1 · Training a native language model

Pulse GRU starts with random weights. It predicts one of 96 symbols at a time using 32-dimensional embeddings and a recurrent state of 96 values. Each recurrent update has reset and update gates and a candidate state. The output distribution predicts the next printable ASCII character or newline. The model is primarily useful for studying language prediction and local adaptation. Expect invented words, faulty reasoning and incorrect answers from free generation.

## Try it in an isolated session

Run `pulse --compact --temporary`. In that session, enter these lines one at a time.

```text
/lm
/score The saffron shuttle circles the violet valley.
The saffron shuttle circles the violet valley.
The saffron shuttle circles the violet valley.
/score The saffron shuttle circles the violet valley.
/lm
/complete The sky is
/generate Write a short description of the sky.
/why
```

The checkpoint fingerprint and average surprise can change after each example. Lower bits per character means the model assigns higher probability to the observed characters. Repeating a line measures memorization. It cannot measure general intelligence.

- Ordinary chat uses the calculator, local memory, reader and rules when appropriate. The GRU ranks phrasings for supported responses and clarifying questions. When matching a related correction, Pulse shows the original question to make possible differences visible.
- `/solve` tries the calculator and stored answers, then looks for evidence or asks for clarification. `/read QUESTION | TEXT` and `/think QUESTION | FACTS` use specialized algorithms.
- `/generate` explicitly requests experimental text. Pulse samples three drafts with a spelling constraint and ranks them by conditional loss. A lower loss cannot verify a factual statement. `/complete` samples a single continuation without the vocabulary restriction. Sampling is deterministic for a given state and prefix. The model has no tool, network, file or shell interface.
- `/shorter`, `/normal` and `/longer` adjust the maximum sample length. `/new` clears transient history. `--core` disables neural generation and neural updates but retains the previous rule and word learning features.
- Saved data is local and unencrypted. Prefer `pulse --compact --temporary` for an unsaved, isolated database. An ordinary session uses the pre-existing `~/.pulse-v2/memory.db`. The secret filter is a heuristic. Never rely on it to protect private material.

## How the network can change

After producing an answer, the native program performs stochastic gradient updates to the output weight matrix and bias, expressed as a difference from the shared checkpoint. The recurrent weights stay fixed. This lets the decoder adapt locally without overwriting the baseline. Each eligible input contributes up to 512 printable ASCII characters. Commands, raw scoring, unsupported characters, recognized secrets and model-generated replies supply no targets. Explicit `/generate` and `/solve` requests contribute their user text. `/correct ANSWER` trains on a supplied answer conditioned on the previous question, and stores the exact pair.

A challenger adds a four- or eight-unit tanh block with zero initial output, trained on the same stream. A new block receives both the recurrent state and the previous block's activations. For each character Pulse compares losses **before** fitting the label. After at least four turns and 96 observations, it can add the challenger if its average advantage exceeds 0.006 bits per character, or remove the last block if removal saves over 0.012 bits. Pruning takes priority. A failed challenger is replaced after 12 turns once enough observations accumulate. The network can have at most three active extra blocks. The decision procedure is fixed. Pulse does not rewrite the optimizer or its own executable.

This is ongoing, bounded adaptation. It can overfit, forget or regress. The next character can be predictable without the model understanding the question. `/lm` shows the sequence of accepted changes through counters. `/forget-patterns` clears all personal neural weights and word transitions. Deleting a correction resets the personal neural weights. Successful deletion of a profile entry or fact resets both predictors. Separate exact corrections and other facts must be deleted separately.

## Training sources

The [sampling code](../tools/lm_data.py) took at most 300 rows per source. The table counts filtered documents, in fitting, validation and test order. Each linked source has its own terms. No raw corpus is shipped.

| Source | Fitting | Validation | Test |
| --- | ---: | ---: | ---: |
| [FineWeb-Edu, Hugging Face](https://huggingface.co/datasets/HuggingFaceFW/fineweb-edu) | 272 | 15 | 13 |
| [FineMath 4+, Hugging Face](https://huggingface.co/datasets/HuggingFaceTB/finemath) | 258 | 14 | 11 |
| [arXiv papers via The Common Pile](https://huggingface.co/datasets/common-pile/arxiv_papers) | 272 | 14 | 13 |
| [NVIDIA Nemotron Cascade 2 SFT, chat](https://huggingface.co/datasets/nvidia/Nemotron-Cascade-2-SFT-Data) | 260 | 14 | 12 |
| [Community Kimi K2.5 traces, ansulev](https://huggingface.co/datasets/ansulev/kimi-k2.5-550k) | 253 | 14 | 12 |
| [OpenO1-SFT, O1-OPEN](https://huggingface.co/datasets/O1-OPEN/OpenO1-SFT) | 274 | 12 | 6 |
| [OpenHermes 2.5, teknium](https://huggingface.co/datasets/teknium/OpenHermes-2.5) | 255 | 11 | 13 |
| [UltraFeedback, OpenBMB](https://huggingface.co/datasets/openbmb/UltraFeedback) | 263 | 19 | 12 |
| [NVIDIA sample, Nemotron-CC-High-Quality](https://huggingface.co/datasets/nvidia/Nemotron-Pretraining-Dataset-sample) | 269 | 8 | 8 |
| [NVIDIA sample, Nemotron-CC-MATH](https://huggingface.co/datasets/nvidia/Nemotron-Pretraining-Dataset-sample) | 259 | 13 | 11 |
| [Dolma 1.7, Allen AI, Wikipedia shard](https://huggingface.co/datasets/allenai/dolma) | 271 | 12 | 16 |
| [Essential-Web v1.0, Essential AI](https://huggingface.co/datasets/EssentialAI/essential-web-v1.0) | 281 | 4 | 14 |
| **Total** | **3,187** | **150** | **141** |

[The Stack v2](https://huggingface.co/datasets/bigcode/the-stack-v2) was excluded because access is gated. The two NVIDIA CC configurations are from the public sample. Review the [NVIDIA Data Agreement](https://huggingface.co/datasets/nvidia/Nemotron-Pretraining-Dataset-sample/blob/main/LICENSE.md) before opting into those inputs. No one needs to accept it to build or run Pulse from this checkout. The community Kimi source is labeled by its uploader. The origin of each trace could not be independently verified.

The sampler normalizes whitespace and ASCII, filters some private-looking patterns, rejects short or mostly nonalphabetic text, truncates long records, and deduplicates by a 160-character prefix. Chat examples retain the first usable exchange, up to 480 question and 1,700 answer characters. Some examples contain partial reasoning or truncated answers. UltraFeedback contributes the highest overall-scored response in each sampled record. This is next-character training on selected examples. It does not implement reinforcement learning from human feedback. Samples come from early rows and shards and are not representative of entire datasets. Some original examples come from other models. Pulse imported no pretrained network or tokenizer.

## Research choices

- [Cho et al.](https://arxiv.org/abs/1406.1078) describe the gated recurrent unit. Pulse uses a single GRU because the recurrent state has a fixed size and fits the native deployment goal. [Transformer attention](https://arxiv.org/abs/1706.03762) offers a different context mechanism. This experiment does not establish superiority over it.
- [Dynamic evaluation](https://proceedings.mlr.press/v80/krause18a.html) motivates fitting incoming text after testing each prediction. [Progressive neural networks](https://arxiv.org/abs/1606.04671) motivate reusing earlier activations. The thresholds, block search and personal update rules are specific to this project.
- [Instruction following](https://arxiv.org/abs/2203.02155) and [compute-optimal training](https://arxiv.org/abs/2203.15556) motivate measuring model and data scale separately from instruction quality. No results from those papers are claimed for Pulse.

## Results

One standard Colab CPU trained all 49,824 parameters for six epochs, about 32.4 million character predictions in total. The best validation loss was at epoch six. The export quantized each of seven tensors to signed eight-bit weights with its own scale. The validation loss went from 6.58085 bits per character at random initialization to 2.46744 after training and 2.47032 after quantization.

On the 141 reserved documents there were 229,600 predictions, with 16 parallel streams and no personal weights. [NumPy replay](../tools/eval_lm.py) independently reproduced the [training report](../models/PulseGRU.json). The compiled C test also checks a prefix probability against the trainer.

| Predictor | Test bits per character, lower is better |
| --- | ---: |
| Character frequencies | 4.85048 |
| Smoothed bigram | 3.87282 |
| Smoothed trigram | 3.22845 |
| Quantized GRU | **2.56866** |

The most likely next character was correct 51.19% of the time. These measurements do not test reasoning, answer accuracy or instruction following. The samples do not support comparisons to frontier assistants. The experimental generator can form words but often loses the topic and produces incoherent sentences. Ordinary conversation favors supported replies over guessing.

### Adaptation and interference

The initial purely personalized decoder overfit after 16 repeats of the same sentence. The final decoder blends its probabilities with those of the original network, starting with a 20% personal weight. After each observed character, it updates this mixture using each decoder's probability of that character and a small chance of switching. Structural trials still compare personalized predictions before an update.

[This six-phrase diagnostic](../tools/eval_online.py) was used to refine the design. Two blocks of widths four and eight were accepted on the development Mac. The related examples were scored without training on them. These few phrases are illustrative and were used during development.

| Mean bits per character | Initial | Personal decoder alone | Final mixture |
| --- | ---: | ---: | ---: |
| Practiced sentence | 2.9876 | 0.4510 | 0.5128 |
| Two similar sentences | 2.9114 | 1.3907 | 1.4512 |
| Three unrelated sentences | 2.5346 | 3.5989 | 2.5454 |

The model still lost a little accuracy on unrelated material. Each comparison uses a fresh session. The personal parameters are a version-specific local binary blob. Changes in the shared model select a new profile. The checksum detects accidental corruption and is not authentication.

### Size

The checkpoint takes 49,860 bytes and the private decoder takes 62,912 bytes including reserved space for trials. A 4,096-word spelling table adds 31,243 bytes of text plus 8,192 bytes of offsets in the executable. The [word list builder](../tools/lm_words.py) uses only fitting examples from FineWeb-Edu, Dolma and FineMath. The tested Mac executable measured 298,560 bytes with the shared checkpoint, dictionary, reader and other native tools included. Process memory, SQLite files and optional indexes use additional space. Training requires substantially more memory than inference.

## Reproduce and verify

A normal checkout includes the weights and needs no network or Python packages for inference after building. Use the repository build prerequisites in the [terminal manual](TERMINAL.md).

```sh
make terminal
python3 -B tests/generation.py build/pulse-terminal
python3 -B tools/eval_online.py build/pulse-terminal
```

Data sampling is separate and optional. In an isolated environment install Requests and PyArrow for the public data, plus NumPy for evaluation. The sampler uses public HTTP endpoints. It caches untracked rows in `build/language-data/`. The default omits the two NVIDIA CC sources. Only after reviewing and accepting the [separate agreement](https://huggingface.co/datasets/nvidia/Nemotron-Pretraining-Dataset-sample/blob/main/LICENSE.md) may you opt into the published mix by adding `--include-nvidia-cc`. Samples and upstream URLs may change. Inspect the counts and compare the hash before training. Use a clean cache to resample.

```sh
python3 -B tools/lm_data.py
```

The published public.json SHA-256 was `1a3527270ec30fdd70507bd2f4f84d7c33025e2e27c573f6d38b137fc9af6d39`. Only an exact match can reproduce the same test set with `python3 -B tools/eval_lm.py`. The sampler normalizes untrusted data to text and never imports remote Python code. Do not mix private messages with an upload.

For local retraining, install PyTorch in a training environment and run `(cd build/language-data && python3 -B ../../tools/train_lm.py)`. For [Colab MCP](https://developers.google.com/colab/api/reference/mcp), follow the official CLI login setup in [Reader](READER.md) and use the approved project, corpus and compute allowance.

```sh
python3 -B tools/colab_lm.py --project YOUR_PROJECT --public-sha256 REVIEWED_HASH --release
```

The Colab command requests a fresh standard CPU and uploads the public sample and trainer. It can consume existing compute units. With `--release` it deletes its new VM after copying and verifying both artifacts, provided there are no remaining sessions. Check runtime status if interrupted. It saves candidates in `build/colab-lm/`. It does not replace the installed model. Review a candidate before copying its two files into `models/` and rebuilding. The seed is fixed but speed, backend and floating point differences can affect training and early stopping.
