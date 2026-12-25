# Pulse · Quran study and language training

`dist/Pulse.html` and choose **Quran study**. The HTML file contains its own data and code. Copy just that file to a device and open it in a browser with JavaScript, WebAssembly and gzip DecompressionStream support. The first study request opens the compressed edition and builds search indexes. The initial load takes more time and memory than subsequent searches. Source links only open external sites if you choose to follow them.

For a smaller file, `dist/Pulse-Pocket.html` contains the complete Arabic and Pickthall texts and the same answer notes. It omits the annotated word reader. [The answer guide](RESEARCH.md) explains how Pulse combines study notes, textual parallels and exact citations. Optional online search uses separate tools and starts disabled.

## Explore the text

| Try | What the reader does |
|---|---|
| `1:1:1` | Selects the first word. Compare the attached preposition with the remaining letters. Select a letter to inspect its marks and counts. |
| `20:94:2` | Shows two annotated roots and an implied first-person pronoun without a written segment. |
| `37:130:3` | Preserves the internal space in this corpus word. |
| `2:1` | Identifies opening letters. Their names do not settle [differences in interpretation](https://quran.com/al-baqarah/1?translations=20). |
| `root:رحم` | Lists matching positions across surahs. Select any word and use **Same form** or a lemma to narrow the comparison. |
| `Al-Ikhlas` or `سورة الإخلاص` | Opens the surah. The chapter and verse selectors also work without typing. |
| “What does the Quran say about patience?” | In chat, tap a reference to check a study note. The reader search ranks matches from the Arabic, glosses and translation. |
| **Find verses with shared roots** | Compares the selected verse with every other verse and returns up to six matches, showing the shared roots. |
| **Practice** | Tests the next word following a source excerpt. Each candidate comes from the corpus. The answer comes from its recorded position. Pulse also reports whether its character model ranked the correct option first. |

Use **Sources** in the reader for credits and notices. The Arabic text is read directly from the edition. Search normalization, model scores and personal corrections leave it unchanged. The reader supplies linguistic evidence. It cannot adjudicate disputed interpretations, issue religious rulings, or cover every reading, commentary, historical context or possible meaning.

## Data and coverage

The Arabic source is [Tanzil](http://tanzil.info) Uthmani 1.0.2, the edition supplied with the [pinned Quranic Arabic Corpus data files](https://github.com/kaisdukes/quranic-corpus-api/tree/17a9062416eccc332111ef3e84f74072d709e187/src/main/resources/data). The files include M. M. Pickthall’s English translation, chapter metadata, word glosses, morphology, lemma senses, the partial syntactic treebank and verse markers. The edition uses all 6,236 numbered verses in 114 surahs. Additional opening formula metadata outside the numbered text is excluded from the training targets and verse display.

The reader uses the [Arabic-script segmentation by mustafa0x](https://github.com/mustafa0x/quran-morphology/tree/8f38b39016824284f9ed16ae15069ff9102c4acf) based on the [Quranic Arabic Corpus by Kais Dukes](https://corpus.quran.com/download/). The fork revises some roots, lemma spellings and grammatical tags. See the [edition notes](../data/quran/SEGMENTS.md), [corpus tag guide](https://corpus.quran.com/documentation/tagset.jsp) and [syntactic relation guide](https://corpus.quran.com/documentation/syntaxrelation.jsp). Dictionary senses use the original corpus lemma identifiers. A word can have multiple senses, and the two annotation editions can disagree. English word glosses are approximate and [depend on context](https://corpus.quran.com/faq.jsp).

| Verified inventory | Count |
|---|---:|
| Word positions with English glosses | 77,429 |
| Distinct fully marked word forms | 18,993 |
| Distinct form and gloss pairs | 35,670 |
| Grammatical segments | 130,030 |
| Implied pronoun segments with no written characters | 208 |
| Distinct root labels | 1,651 |
| Distinct lemma labels | 4,776 |
| Root annotations | 50,269 |
| Positions matched to additional dictionary senses | 27,566 |
| Positions in the partial syntactic treebank | 32,617 |
| Direct links between distinct words displayed | 15,283 |
| Distinct non-space Unicode letters and signs | 60 |

Letter counts reflect the exact code points of this edition, including marks and variant letter shapes. They differ from counts that merge spellings or count pronounced sounds. The reader groups a written base with subsequent signs and lists observed roles where a letter forms a whole segment. Most individual letters do not have standalone translations. Grammatical particles can carry meanings, and their role depends on context. The syntax panel omits implied nodes and phrase links. Its arrows connect words at recorded positions, even when the annotation concerns only part of the word.

Search uses an unmarked spelling index for ordinary Arabic, exact spellings for form and lemma links, and a normalized fallback for unknown root labels. English search uses token matches and inverse document frequency. It can miss synonyms and retrieve passages using a word in another sense. Related verses use cosine similarity on sets of roots weighted by inverse document frequency. A shared root alone cannot establish theological equivalence.

The [source manifest](../data/quran/manifest.json) records the upstream revisions and SHA-256 digests. [Ingestion](../tools/quran_data.py) checks hashes and requires every verse to match its joined segments and word boundaries exactly. [Packing](../tools/study.py) decompresses the result and verifies the references, Arabic, English, word glosses, segment strings, dictionary matches and relation links. Checks preserve source alignment without independently certifying a translation or interpretation. See `dist/coverage.json`, [the original notices](../data/quran/NOTICES.txt), [Tanzil terms](https://tanzil.net/docs/Text_License) and the [included license](../data/quran/GPL-2.0.txt). Keep the source credits, notices and original Arabic with the edition.

## What was trained

**Character prediction.** [The trainer](../tools/train_language.py) initializes a network with random seed 1729. Each target is the next character within one verse field. The three fields are the original Arabic, the joined English word glosses and the Pickthall translation. English is lowercased. Field-specific padding starts each new field. The vocabulary of 112 includes four reserved symbols. The network uses eight prior characters, eight learned coordinates per symbol, a 36-unit ReLU layer and a 112-way softmax. The implementation computes gradients and applies Adam in batches of 1,024. The five learning rates are 0.011, 0.006, 0.004, 0.0025 and 0.0015. NumPy handles arrays in the trainer. The model uses no downloaded language weights or external inference service.

The network has 7,380 parameters. Each of five blocks is quantized to signed bytes with a separate float scale. The header, Unicode vocabulary and scales bring the total to **7,632 bytes**. One complete pass has 2,369,181 character targets. The first four passes exclude every twentieth verse by global one-based index, keeping all its fields together. After saving the evaluation checkpoint, a fifth pass includes every verse.

| Development measurement before the all-verse pass | Correct next characters | Accuracy |
|---|---:|---:|
| Random initial network | 868 / 123,636 | 0.70% |
| Most frequent training character in each field | 22,088 / 123,636 | 17.87% |
| Quantized network, Arabic | 19,043 / 36,663 | 51.94% |
| Quantized network, word glosses | 22,621 / 44,183 | 51.20% |
| Quantized network, Pickthall | 20,993 / 42,790 | 49.06% |
| Quantized network, all fields | 62,657 / 123,636 | 50.68% |

[Training results](../models/training.json) include loss and file hashes. [Pulse-eval.bin](../models/Pulse-eval.bin) is the validation checkpoint. [Pulse-Language.bin](../models/Pulse-Language.bin) is the final all-verse model embedded in all three pages. The validation set shares language, vocabulary, recurring phrases and style with training. These measurements assess character prediction only. The final model has seen those verses. This experiment supplies no evidence of consciousness, comprehension or large-model conversation quality.

**Word learning.** `dist/Pulse-Words.tsv.gz` contains the full empirical counts. Divide the observations for a gloss by the total for its spelling to estimate its conditional frequency. Before the all-verse count, a most-frequent-gloss baseline saw 3,415 of 4,113 held-out positions by spelling and matched the exact English string at 1,438 positions. Punctuation, case and context count. The reader always shows the gloss at the selected position. It lists observed alternatives when the same spelling has multiple glosses.

**Chat learning.** All three pages train a separate 4 KiB personal layer from eligible messages. It affects word suggestions and draft ranking. It cannot alter study passages. The C engine learns examples and correctable response patterns. See [chat examples and privacy controls](CHAT.md).

## Size and reproduction

The compressed study payload is 1,557,212 bytes in this build. Encoding it into the self-contained HTML, together with chat and studio, produces about 2.29 MiB. The pocket page takes about 921 KiB. The compact chat page takes about 197 KiB and omits the reader. Browser RAM use is larger than file size. A full browser plus the in-memory text and search indexes cannot operate in a few KiB.

The separate [C inference library](../src/language.c) reads the model from caller-owned memory, which can be read-only flash. Validate it with `ml_valid`, initialize an eight-byte context with `ml_begin`, then call `ml_predict` before feeding each actual code point to `ml_push`. Field identifiers 1, 2 and 3 select Arabic, glosses and English translation. Use a trusted model with the published hash and IEEE binary32 support. The Cortex-M4 cross-build produced 596 bytes of code and constants for the predictor and reported a 176-byte prediction stack frame. Firmware, input decoding, hardware support, interrupts and the model itself require additional space. A physical board has not been tested.

From the kit directory, with Python 3.9 or later, Make and a C99 compiler, run the following checks. The web build also requires Zig 0.13.0. Browser tests require Node, Playwright and its Chromium binary.

```sh
make language-test
make check
make arm
make web ZIG=/path/to/zig
make webtest ZIG=/path/to/zig
```

To train new weights locally, install NumPy in the build environment and run the following commands. Training replaces both checkpoints and the report. Floating point differences between systems can change results. No network access is needed once the build tools are present.

```sh
make train-language PYTHON=/path/to/python-with-numpy
make web ZIG=/path/to/zig
python3 tools/bundle.py
```
