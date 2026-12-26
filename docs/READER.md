# Pulse Reader

Pulse 3 uses the established 2.5 reader by default and adds an [experimental evolved verifier](PULSE-3.md). It can select a sentence from an English passage. It quotes existing text. It can miss a relevant sentence or return a superficially related one, especially when the question assumes something false. Check the excerpt against the original source.

## Use it offline

```sh
pulse --temporary '/read When did the library open? | The town has a park. The library opened in 1998. It has a green roof.'
```

The reader works without a database or Python once the terminal is built. A turn can contain up to 2,047 bytes. The reader considers at most 24 distinct content terms and 48 sentences. It uses ASCII English token boundaries, retains original UTF-8 text and skips sentences with no matching term. It does not send a user's question to Google. Shell history may store command arguments. Use interactive chat for private text.

For a broader collection, run `make terminal-reader` once. This builds `~/.pulse-v2/reader.db` from 20,239 Wikipedia paragraphs across 477 article entries in the two official SQuAD 2.0 splits. The database contains titles, paragraphs and paragraph numbers. It excludes benchmark questions and labels. It occupied 32,632,832 bytes with the tested SQLite build. The original two downloads also occupy about 43 MiB under `build/training/`. The optional index can be removed independently of personal memory.

```sh
pulse '/wiki What is the capital of France?'
```

The index uses SQLite FTS5 to retrieve up to 20 candidate paragraphs. The reader requires coverage of the query terms and checks for numeric evidence on date and quantity questions. It also tries the index on unresolved chat questions after local research. The output gives a snapshot title, paragraph number within the dataset article, and a link to the current Wikipedia page. Articles can be dated and differ from their current versions. A live link opens only if the user follows it. Temporary mode ignores this index.

## Model and measurements

See the [architecture review](ARCHITECTURE-2.5.md) for research sources, a description of the two neural networks and the self-improvement procedure. Type `/why` after reading to see the question type, eligible sentence count and verifier decision.

The 2.5.0 model was trained locally on a CPU using the public [Stanford SQuAD 2.0 dataset](https://rajpurkar.github.io/SQuAD-explorer/). It uses the same article order as 2.1. The fitting split contains 123,246 questions with 618,818 candidate sentences. The trainer reserves 3,623 questions to set the cutoff and 3,450 more for checkpoint selection. All splits separate whole articles. One-digit numbers now count as content terms.

The initial model trained for 12 ranker epochs and 18 verifier epochs. Two accepted rounds added four ranker epochs and six verifier epochs each, plus a learned term table. Round three failed the selection criteria. The fallback table update missed the required improvement by about 0.026 percentage points. The [selected model](../models/Reader.json) uses 3,464 float32 values including the cutoff and a 4,096-byte term table. This totals **17,952 bytes**. Program code, stack, memory database and public index are separate.

### Development results

Each of the 11,873 questions comes with its original paragraph. The official development split includes 5,928 answerable and 5,945 unanswerable questions. A selection counts as supported when the returned sentence contains an entire annotated answer span. This can overstate actual comprehension.

| Compiled C reader | [2.1.0](https://github.com/haideralihadi-sync/Pulse/blob/v2.1.0/models/Reader.json) | [2.5 without feedback](../models/Reader-no-feedback.json) | [2.5 with feedback](../models/Reader.json) |
| --- | ---: | ---: | ---: |
| Supporting sentence ranked first before cutoff | 5,062 | 5,189 | 5,202 |
| Supported returns | 3,173 | 3,675 | 3,792 |
| Correct rejections | 3,532 | 3,633 | 3,805 |
| Supported returns / all returns | 55.68% | 59.88% | 62.06% |
| Supported selection or correct rejection / all questions | 56.47% | 61.55% | **63.99%** |

With the same seed and architecture, feedback produced 289 more correct decisions than the zero-round control. The final model returned 6,110 sentences, including 2,318 without a labeled answer. It declined 1,958 answerable questions and chose an unsupported sentence on another 178. Simple exact word overlap placed a supporting sentence first on 4,872 questions. The new reader ranked one first on 87.75% of answerable examples before the cutoff.

These are development measurements from a single seed. Earlier work consulted the same development dataset. A fresh independent test is necessary to estimate generalization. This experiment says nothing about performance on open-domain retrieval, writing, or other languages.

## Reproduce locally

Use the standard build environment for inference and evaluation. The first evaluation downloads the checksum-pinned development data if missing. The optional training environment also needs NumPy. The published run used Python 3.13 and NumPy 2.5.5.

```sh
make terminal-check
make evaluate-reader
python3 -B tests/colab.py
python3.13 -m venv build/train-env
build/train-env/bin/python -m pip install --only-binary=:all: numpy==2.5.5
build/train-env/bin/python -B tests/reader.py
make train-reader PYTHON=build/train-env/bin/python
make improve-reader PYTHON=build/train-env/bin/python
```

`make train-reader` starts from random weights and writes the candidate to `build/reader/`. `make improve-reader` starts at the shipped checkpoint and writes to `build/improve/`. Both run compiled C evaluation against the candidate report. A result of `selected_round: 0` retains the initial weights. To reproduce the control, run the following commands.

```sh
build/train-env/bin/python -B tools/train_reader.py --rounds 0 --output build/control
python3 -B tools/evaluate_reader.py --model build/control
```

The trainer accepts zero through eight rounds. Results can differ on other CPUs or numerical libraries. To review a new release, compare the resulting report and validation metrics, copy the selected pair of files into `models/` on a development branch, then repeat `make terminal-check evaluate-reader`. Training uses only the two pinned public files. It has no access path to private chat logs or personal memory. The installed terminal never starts training on its own.

## Train using Colab MCP

The 2.1.0 run used Google Colab. For an optional new run, use Python 3.13, a Google account with Colab access and a [Google Cloud quota project](https://docs.cloud.google.com/docs/quotas/set-quota-project) with the Colab API enabled. The caller needs service usage permission. The [official Colab CLI](https://github.com/googlecolab/google-colab-cli) handles Google sign-in. Review the requested access in Google's consent screen. Enter any code only in the local CLI and keep credentials outside the repository.

```sh
python3.13 -m venv build/colab-bin
build/colab-bin/bin/python -m pip install --only-binary=:all: google-colab-cli==0.8.1
build/colab-bin/bin/colab sessions
build/colab-bin/bin/python tools/colab_reader.py --project YOUR_PROJECT_ID --check
build/colab-bin/bin/python tools/colab_reader.py --project YOUR_PROJECT_ID
```

On subscribed accounts, add `--use-allowance` to the training command only if willing to use Colab compute units. Use an account with no unrelated CPU runtimes open. The client can reuse a standard CPU and creates its own kernel. A separate kernel shares the VM filesystem. The client requests no accelerator and never mounts Drive. It sends only `tools/train_reader.py`, `src/terminal/features.c` and `src/terminal/reading.h`. The remote trainer fetches the two public datasets. Logs, personal chat, private archives, local databases and secrets are excluded.

Only the downloaded model and report go into `build/colab-reader/`. The client closes its own kernel, leaving the VM available. **Release your job's VM in Colab when finished** to stop potential idle usage. Releasing the VM discards its runtime files. The project remains available for a later, explicitly started training run.

## Data and terms

[Stanford SQuAD 2.0](https://rajpurkar.github.io/SQuAD-explorer/) by Rajpurkar, Jia, Liang and collaborators contains questions about passages by Wikipedia contributors. See the [dataset paper](https://aclanthology.org/P18-2124/) and [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The index retains the passage text, rearranged for search with source identifiers. The original dataset and the index are excluded from Git. See [notices](../NOTICE.md).
