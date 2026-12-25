# Pulse

**`dist/Pulse-Pocket.html`** · `dist/Pulse.html` · `dist/Pulse-Chat.html` · [Answers and research](RESEARCH.md)

Pulse runs locally. Open a file in **dist** in a modern browser. No account, server, package installation or network connection is needed to use the built pages. The C99 chat and studio cores use integer arithmetic without a heap. A separate character predictor uses byte weights and floating point scales. No ML framework runs on the device.

## Background learning on macOS

[Use Pulse on this Mac](BACKGROUND.md) to schedule public research with the app closed. The per-user worker runs every minute while the Mac is logged in, awake and online. There is no daily Pulse limit. The local SQLite archive keeps prior lessons and changed revisions. Open the private Mac launcher and select **Learn → On this Mac** to inspect or pause it. The standalone pages work independently.

## Let Pulse choose what to learn

Choose **Learn → Start learning**. Leave the starting topic blank, or give Pulse a public subject such as `photosynthesis`. Keep the tab visible. Pulse searches public sources, picks follow-up topics from the results and trains a small local model to recognize questions about them. Open **Learn** again to see why it chose a topic, inspect sources, rate a lesson or pause. Try asking “Which process converts light energy into chemical energy?” after studying photosynthesis, even with the network off.

In a browser tab, ongoing sessions start with three topics, then aim for one every minute. The small active model keeps recent lessons ready. Earlier lessons remain searchable in a separate browser archive for as long as the browser retains site data. Both browser network features start off. See [how self-learning works](RESEARCH.md#self-learning).

## Quran answers and research

`dist/Pulse-Pocket.html` for a single file with all 6,236 numbered ayahs in Arabic and English. Ask “What does the Quran say about patience and prayer?” and tap a citation. Try “Compare 2:45 and 2:153” or “Explain 55:14”. Pulse combines prepared study notes and passage retrieval. Some questions have only text matches. Feedback changes future rankings for matching topics.

Web access starts off. Enable **Web off → Enable for chat** to let Pulse look up unanswered public questions through Mwmbl and Wikipedia. The providers receive search terms. Saved excerpts are available offline. [Read about sources, limits and controls](RESEARCH.md) before using personal information.

## Quran study and the character model

Choose **Quran study** or enter `1:1:1` in the full app. Tap a word to inspect its gloss, grammar, individual letters and marks. Try `root:رحم`, `20:94:2` or “What does the Quran say about patience?” in chat. Use **Find verses with shared roots** to compare passages. **Practice** compares your choice to the source text.

The 7,632-byte character model was trained from random weights on the Arabic verses, English glosses and Pickthall translation. All three browser pages use it. The full edition also includes the complete numbered Arabic text, word annotations and study tools. The model alone cannot reconstruct that library. See [the guide](QURAN.md) for coverage, edition details, evaluation and training commands.

## Chat

Open any page in a browser with JavaScript and WebAssembly. Try **Learn a rule**, send the examples and choose **Predict Ride 10**. Then reply “Actually, it is 34” and ask “What is Ride 12?” to see how an exception changes the prediction.

Personal memory starts empty. Chat learns facts, corrections and word patterns. It follows short chains of facts and learns some reusable responses from examples. The browser uses a 4 KiB personal learning layer for word suggestions and drafts alongside the C engine. The small and standard native chat memories occupy 1,971 and 8,091 bytes respectively, plus code, stack and I/O. The system has limited English grammar and lacks broad world knowledge. See [CHAT.md](CHAT.md) for examples, limitations and measurements.

Run `make chat` followed by `build/pulse-chat personal.mchat` to chat from a POSIX terminal. Chat saves use `.mchat`. The original studio saves use `.pulse`. The two systems have separate memory. To move chat memory between pages, use **Manage memory → Export** and **Import**.

## Learning studio

In `dist/Pulse.html`, choose **Learning studio** from the sidebar. On a narrow screen, open the layers icon first. Use **Chat** to return. The studio has four independent learners in one fixed-size state file. When a phone's file viewer only shows a preview, open the page in a full browser or serve the same static file from a web host you control.

Choose a tab and press **Try a demo**, or teach a blank model. A demo replaces just that tab after confirmation if it has data. Each learner starts empty on first use. **Export** saves all four modes. **Import** replaces all four. Browser storage can expire or be unavailable for local files. Keep an exported copy of important examples. Exports contain readable data and are unencrypted.

| Mode | First experiment | How it learns |
|---|---|---|
| Text | Teach “Where are my keys?” → “In the blue bowl.” Then ask “Where are my keys now?” | Remembers labeled examples. Repeating the same normalized phrase corrects its reply. |
| Sequences | Learn `ABACABACABAC`. Compare contexts `BA` and `CA`. | Each new byte provides its own training target. Predictions never feed back into training. |
| Numbers | Leave the class blank. Teach `20,36,170` and `24,40,172`. Check `200,180,20`. | Groups similar readings automatically. Enter a class to train a classifier instead. |
| Sketch | Choose the demo, draw a large digit and press **Recognize**. Select the right digit and press **Teach this digit**. | Learns ten classes with a quantized single-layer perceptron. The weight maps show which pixels favor each digit. |

Pulse has no built-in language knowledge, general reasoning or autonomous browsing. It only sees the observations you supply. Text replies come from stored examples. A word like “don't” can change meaning without changing enough of the score. Keep a person in control of any action based on a prediction.

## Size and deployment

One KiB is 1,024 bytes. The model size is the persistent working state in RAM. Storage for code, stack, inputs, optional serialization buffers and host software is additional.

| Resource or limit | Small | Standard |
|---|---:|---:|
| Model state in RAM | 2,032 B | 8,172 B |
| Serialized file, including 12-byte header | 2,044 B | 8,184 B |
| Cortex-M4 core object, text and constants | 4,497 B | 4,557 B |
| Estimated deepest core stack chain on that build | 408 B | 528 B |
| Phrases / distinct replies | 12 / 6 | 40 / 16 |
| Phrase / reply limit in UTF-8 bytes | 47 / 63 | 71 / 111 |
| Stored transitions across four orders | 80 | 320 |
| Numeric channels / centers / named classes | 8 / 8 / 4 | 16 / 24 / 8 |
| Image input and class count | 4×4, 10 classes | 8×8, 10 classes |

The ARM figures come from cross-compiling with Apple Clang 21, Thumb Cortex-M4, `-Oz` and `-ffreestanding`. Both objects had no unresolved symbols. Stack estimates sum the reported frames for `mt_ask`, `find_word` and `equal_span`. They exclude application calls and interrupt handlers. Reserve additional headroom and check your own linker map and stack usage. No physical microcontroller or phone was tested.

The full edition is about 2.25 MiB on disk. Pocket takes about 888 KiB and compact chat about 164 KiB. The embedded studio WebAssembly module is about 10 KiB before base64 and uses one fixed 64 KiB memory page. The chat module has separate memory. The browser, JavaScript, drawing surface and local storage use additional memory. Opening Quran study decompresses the edition and builds indexes that require many more megabytes. For a board with a few KiB of RAM, use the native core directly.

## Native quick start

Run these commands in the project directory on a POSIX system with Make and a C99 compiler. No package installation is needed for native training.

```sh
make
build/pulse my.pulse lessons < examples/lessons.tsv
build/pulse my.pulse ask 'Where are my keys now?'
build/pulse my.pulse teach 'Where are my keys?' 'On the hook.'
build/pulse my.pulse list
build/pulse my.pulse feed ABACABACABAC
build/pulse my.pulse next BA
build/pulse my.pulse learn idle 20 36 170
build/pulse my.pulse classify 24 40 172
build/pulse my.pulse cluster 10 10 10
build/pulse my.pulse check 190 180 250
build/pulse my.pulse image 0 < examples/zero.txt
build/pulse my.pulse info
build/pulse models/digits.pulse image < examples/zero.txt
```

- A new path starts empty. Write operations save by renaming a temporary file after training succeeds. Use one writer at a time.
- `lessons` reads one phrase, one tab and one reply per line, with no header. Errors leave the previous file unchanged. `forget INDEX` removes an example by the ID shown in `list`.
- `feed` without an argument consumes arbitrary bytes from standard input. Only the learned statistics and four-byte tail persist.
- `image` consumes a row-major grid of whitespace-separated intensities from 0 to 16. Supply a digit to train, or omit it to predict. The same API can classify other equally shaped feature grids using class IDs 0–9.
- `build/pulse-small` uses the small profile. Its files are incompatible with the standard browser build. [models/digits-small.pulse](../models/digits-small.pulse) and [models/digits.pulse](../models/digits.pulse) are ready-to-use models with only the digit learner trained. Copy them before continued training if you want to retain the original weights.

## Embed the C core

Add [include/pulse.h](../include/pulse.h) and [src/pulse.c](../src/pulse.c) to your firmware. Define `PULSE_SMALL` consistently for each translation unit to select the small profile. [examples/device.c](../examples/device.c) demonstrates static allocation. The core requires 8-bit bytes and exact-width integer types. No file system is required.

```c
#include "pulse.h"
static mt_model brain;  /* zero initialization starts empty */

int predict_event(uint8_t observed) {
    mt_observe(&brain.stream, observed);
    return mt_next(&brain.stream, 0).byte;
}
```

Use `mt_init` to clear a whole model. For one mode, clear just its substructure to zero. Pointers returned for text and labels borrow model storage until mutation. Give each task its own model or synchronize access. For a tighter RAM budget, allocate only the desired substructure, such as `static mt_stream events;`.

Use separate buffers of `MT_FILE_SIZE` for `mt_save` and `mt_load` when persistence is needed. The file format uses a byte-only layout with a version, profile ID, payload size and checksum. The loader checks lengths, index bounds, counts and string termination before committing. The checksum detects accidental damage and provides no authentication.

## What the algorithms do

- **Text** uses ASCII case folding, word boundaries, inverse frequency weighting, adjacent word order and one-edit tolerance for longer alphabetic words. Matching favors exact tokens and penalizes unseen substitutions. Replies need a score of at least 52 and an eight-point lead. Scores describe similarity, not probability. Non-ASCII tokens need exact bytes. Long text, negation and paraphrases with little shared vocabulary are difficult.
- **Sequences** use the longest previously observed suffix of up to four bytes, with shorter contexts and a global byte histogram as fallbacks. The model ages high counts and replaces infrequent transitions at capacity. Long-range rules and unpredictable streams will defeat it. The displayed 12-byte continuation is a greedy rollout.
- **Numbers** use online vector quantization. Normalize inputs to comparable 0–255 channels and keep the same width for the whole mode. A center represents a local group with an integer moving average. A class can have several centers. An RMS distance above 32 triggers novelty. Competing classes within four units cause abstention. Once capacity is full, adding a new center fails. The first center for a named class and the first automatic group are learned separately.
- **Sketches** use ten signed 8-bit weight vectors. Training seeds each class with its first feature grid. Later low-margin examples raise the target score and reduce the strongest rival's score, with saturation. A tie returns unknown. When only one digit has been taught, it is the only possible prediction for a nonempty image. The recognizer cannot reliably reject arbitrary doodles.

## Verification and reproduction

```sh
make test
make check
make bench
make arm
```

`check` runs AddressSanitizer and UndefinedBehaviorSanitizer for both profiles. `arm` cross-compiles with Clang and emits stack reports in `build/`. For the standalone page use Python 3 and Zig 0.13.0. The optional UI tests require Node, Playwright and its Chromium browser.

```sh
make web ZIG=/path/to/zig
make webtest ZIG=/path/to/zig
```

The offline browser tests exercise chat and all studio modes at widths of 320, 390, 850 and 1280 CSS pixels. They include drawing a zero, correction, reloading, invalid imports, and a browser → CLI → browser snapshot round trip. Separate checks cover Quran study and browser language learning at 320, 390 and 1280 pixels. Native language validation requires Python 3.9 or later and the included data.

### Measured development results

| Task | Small | Standard |
|---|---:|---:|
| Handwritten digits, held-out portion | 300/360 (83.3%) | 320/360 (88.9%) |
| Iris, 5-fold validation | 129/150 (86.0%) | 129/150 (86.0%) |
| Repeated `ABACABAD`, predict before update | 996/1,000 | 996/1,000 |
| Authored text variations / unknowns declined | 12/12 and 6/6 | 12/12 and 6/6 |

On the development Intel Mac, one optimized standard-profile run averaged 1.49 µs per text query against eight examples, 0.19 µs to re-teach one of those examples, 0.061 µs for a two-channel numeric prediction and 0.084 µs for a next-byte prediction plus observation. [tests/bench.c](../tests/bench.c) uses 50,000 iterations per timing and excludes file I/O. Device speed, input length and memory occupancy matter.

The digit benchmark trained on the first 1,437 rows of the local scikit-learn Digits CSV with five deterministically shuffled passes. The host training tool averaged weights over updates before quantizing. The last 360 rows never contributed updates, although results guided the training method. Screen drawings differ from dataset inputs. Iris used every fifth row in turn for evaluation, rounding centimeters times 30 for each channel. There were 16 abstentions and five wrong labels per profile. Text examples helped tune matching. These development checks do not measure general intelligence.

To rerun the data benchmarks, point `DATA` to the scikit-learn data directory containing `digits.csv.gz` and `iris.csv`. Only the data files are read. All training and prediction use this project's C code. The host evaluation program uses additional space to store the datasets, training order and averaging buffers.

```sh
make evaluate DATA=/path/to/sklearn/datasets/data
cmp build/digits.bin web/digits.bin
```

The optional demo weights in [web/digits.bin](../web/digits.bin) were trained from scratch on the scikit-learn copy of the [UCI handwritten digits dataset](https://archive.ics.uci.edu/dataset/80/optical+recognition+of+handwritten+digits) by E. Alpaydin and C. Kaynak. The numeric evaluation uses the scikit-learn copy of R. A. Fisher’s [Iris](https://archive.ics.uci.edu/dataset/53/iris). Both datasets use [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The package contains no raw benchmark datasets.
