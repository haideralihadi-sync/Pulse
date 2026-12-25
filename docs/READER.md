# Pulse Reader

Pulse 2.1 can select a sentence from an English passage. It quotes existing text. It can miss a relevant sentence or return a superficially related one, especially when the question assumes something false. Check the excerpt against the original source.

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

The training code initializes a 28-input, 16-hidden-unit neural network from scratch. It scores one sentence at a time with a rectified linear layer and a binary classification objective, optimized by Adam over 12 epochs. The features cover token overlap, word proximity, question type, dates, numbers and competing sentences. A positive training example contains an entire annotated answer span. An unanswerable question supplies negative examples. These features and the cutoff limit what the model can infer.

The standard CPU job ran on Google Colab using its [remote MCP endpoint](https://developers.google.com/colab/api/reference/mcp). It used 123,246 training questions and 618,711 candidate sentences. Another 7,073 questions from separate training articles set the cutoff by balancing the supported answer rate and rejection rate. All 481 parameters and one cutoff use 32-bit floats, totaling **1,928 bytes**. The executable, SQLite, stack and optional data are separate.

The table reports the C reader on the 11,873 official development questions, each given its original paragraph. These are sentence-selection measurements. They do not measure exact answer generation, open-domain search quality or overall intelligence.

| Measurement | Count | Rate |
| --- | ---: | ---: |
| Word overlap selects a supporting sentence on answerable questions | 4,871 / 5,928 | 82.2% |
| Reader selects a supporting sentence before the cutoff | 5,062 / 5,928 | 85.4% |
| Reader returns a supporting sentence after the cutoff | 3,173 / 5,928 | 53.5% |
| Reader declines an unanswerable question | 3,532 / 5,945 | 59.4% |
| Returned sentences containing an annotated answer | 3,173 / 5,699 | 55.7% |
| Supported selection or correct abstention on all questions | 6,705 / 11,873 | 56.5% |

The initial Python scorer credited five ties with zero matching terms. The published [report](../models/Reader.json) and trainer count those as misses, consistent with C. The correction leaves all thresholded counts and the Colab weights unchanged. The development results informed the review of the first prototype. The cutoff uses training articles only. An independent test set is still needed to measure generalization.

## Reproduce locally

```sh
make terminal-check
make evaluate-reader
python3 -B tests/colab.py
# Training only, in an environment with NumPy installed
make train-reader
```

The evaluation compiles the actual C feature extractor and scorer. The training script downloads missing Stanford files with pinned SHA-256 checksums and writes candidates in `build/reader/`. It leaves the checked-in model intact. The identical seed may yield different parameters with other CPUs, NumPy versions or floating-point libraries.

## Train using Colab MCP

Use Python 3.13, a Google account with Colab access and a [Google Cloud quota project](https://docs.cloud.google.com/docs/quotas/set-quota-project) with the Colab API enabled. The caller needs service usage permission. The [official Colab CLI](https://github.com/googlecolab/google-colab-cli) handles Google sign-in. Review the requested access in Google's consent screen. Enter any code only in the local CLI and keep credentials outside the repository.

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
