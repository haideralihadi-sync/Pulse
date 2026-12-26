# Pulse 4 terminal manual

Build with `make terminal`. Run `./build/pulse-terminal` or install with `make install`. This installs a native executable as `~/.local/bin/pulse` and a checksum receipt next to it. The installer refuses to replace a different executable. The standalone core needs no browser, daemon, GPU or inference service. See the [language model guide](PULSE-4.md) for native generation, local adaptation and training measurements. The native executable links the system SQLite library, plus Accelerate, ImageIO and CoreGraphics on macOS. A build needs Make, Python 3.9+, SQLite 3.38+ development headers and a C99 compiler. JavaScript and Python runtimes are unnecessary for chat.

The [V4 continuation](V4-CONTINUATION.md) adds an offline comparison against the frozen model. Check `/lm` for paused or active personal predictions. Try `Add 375 and 168.` or `Zara is older than Ana. Mina is younger than Ana. Who is oldest?` followed by `/why`. Use `/generate` for unverified neural text.

## Starting and saving

| Invocation | Behavior |
| --- | --- |
| `pulse` | Chat with the local Transformer and native tools. |
| `pulse --compact` | Use the earlier character GRU without loading the Transformer into working memory. |
| `pulse --core` | Use only native reasoning, reading and learning. |
| `pulse --evolved` | Select the experimental verifier. |
| `/model` and `/learning` | Inspect generator availability, adaptive predictor and reader layers. |
| `/generate REQUEST` and `/solve REQUEST` | Sample an experimental reply or try a grounded response. |
| `/lm` and `/score TEXT` | Show weight changes or score a phrase without learning it. |
| `/complete TEXT` | Continue a prefix without dialogue roles. |
| `/tokens TEXT` and `/probe` | Inspect byte-level token IDs or the shared model's numerical test in V4. |
| `/reflect` | Check conflicts, goals and questions worth asking. |
| `/correct ANSWER` and `/corrections` | Save and list exact corrections. Use `/forget-correction ID` to remove a pair. |
| `/predict WORDS` and `/forget-patterns` | Inspect a continuation or clear word transitions and personal neural parameters. |
| `pulse` | Interactive session. Use `/quit` or Ctrl-D to exit. |
| `pulse --temporary` | Isolated in-memory session. No access to saved facts, the research archive or the study pack. Explicit file inspection still reads the specified file. |
| `pulse 'Can Pip fly?'` | One turn with local persistence. Shell history can retain the argument. |
| `pulse --device` | Report CPU and memory information exposed by the OS. |
| `pulse --bench` | Time the in-memory rule test. |
| `pulse --version` | Print the native version. |
| `pulse '/read QUESTION \| PASSAGE'` | Select evidence from supplied text. Works in temporary mode. |
| `pulse '/think QUESTION \| COMPARISONS'` | Compare items using only the supplied relations. |
| `pulse '/wiki QUESTION'` | Search the optional [offline reading index](READER.md) built with `make terminal-reader`. |

Normal mode creates `~/.pulse-v2/memory.db` in a private directory. The database contains facts, learned word associations, pending chat questions, word transitions, personal neural parameters, corrections, length preference, tasks, feature summaries and labels. It does not retain a full transcript. The database is unencrypted. Avoid entering secrets. The sensitive-input filter recognizes only some phrases. Custom `PULSE_HOME` paths must be real, owner-only directories. Back up the directory while Pulse is closed. You can remove the installed binary and its checksum receipt without deleting your data.

The original browser data remains in the original browser profile. The terminal starts with separate personal memory. The installed Mac public research archive remains available read-only.

## Comparisons and evidence

```text
/think Is Mira taller than Leo? | Mira is taller than Jo. Leo is shorter than Jo.
/why
/think What is earliest? | Test is after Build. Ship is after Test.
/think Who is the oldest? | Ana is older than Ben. Cal is older than Ben.
```

The answers are yes, Build and unknown. The last example gives no ordering between Ana and Cal. Use one comparison type per turn with at most 48 single-word names and 48 period-separated statements. Use ASCII letters, numbers, underscores or hyphens in names, beginning with a letter or number. A cycle invalidates the set. The general input limit still applies.

| Comparisons | Extremes |
| --- | --- |
| taller than, shorter than | tallest, shortest |
| older than, younger than | oldest, youngest |
| faster than, slower than | fastest, slowest |
| heavier than, lighter than | heaviest, lightest |
| larger than, smaller than | largest, smallest |
| higher than, lower than | highest, lowest |
| before, after | earliest, latest |
| earlier than, later than | earliest, latest |

Ask `/why` immediately after a comparison to see numbered supporting statements, after `/read` to inspect a verifier decision, or after a successful `/wiki` search to inspect the selected passage. A new question clears the trace. Comparison premises and supplied reading passages stay out of saved facts.

## Chat and reasoning

Try these lines in a fresh `pulse --temporary` session.

```text
Hi, how are you doing today?
Tell me about yourself
What are you doing right now
/memory
/facts
My name is Ada.
Can you tell me my name?
```

The first three turns leave both lists empty. The last question recalls Ada. Pulse recognizes common English greetings and questions, including some informal phrasing without a question mark. It checks the whole turn before saving a statement. Put teaching and questions on separate lines. Use `Remember: NOTE` to save a note explicitly. For an ambiguous statement, add a question mark or start with `/solve` to keep it out of both fact stores.

Ordinary chat and `/solve` use built-in replies, calculations, supplied examples, local notes and supporting passages. Pulse can ask for clarification when evidence is missing. Check `/why` for the source of an answer. Free-form neural text requires `/generate` or `/complete` and may contain invented details.

The word predictor and personal model still learn from eligible messages, including questions. Their counters under `/learning` can increase while `/memory` and `/facts` remain empty. Use `pulse --temporary` to discard all session updates when you exit.

To try a chain of observations, enter the following.

```text
Pip is a robin. A robin is a bird. A bird can fly.
Can Pip fly?
Why?
Pip cannot fly.
Can it fly?
```

The first answer follows three observations. The second uses a direct exception. If you then say “Pip can fly”, two direct observations conflict. Pulse will point out that conflict. Check `/facts` and remove the erroneous observation by ID with `/forget 4` if 4 is the one you meant. The next query recomputes the path. The ID numbers depend on your own history.

Use short sentences in the forms “X is a Y”, “X is not a Y”, “X can Z” or “X cannot Z”. Ask “Is X a Y?”, “What can X do?” or “Can X Z?”. Subjects, categories and abilities are limited to 79 bytes each. The graph uses lowercase ASCII matching. Each command line holds at most 2,046 bytes and the original small chat parser accepts 383 bytes. For longer prompts, use `/generate` to request model output. A period followed by whitespace separates graph statements. Use one kind of statement per turn.

- `/focus` shows the current four-subject context. `/new` discards that context without deleting persistent observations.
- `/why` shows the graph evidence for the last inference. `/facts` lists the most recent 50 direct graph observations.
- `/memory` shows separate short chat memories such as “My name is Ada.” Remove one with `/forget-chat ID`.
- Ask “What is 15% of 240?” for a calculation. Try “Ride 2 = 9. Ride 4 = 15. Ride 6 = 21.” followed by “What is Ride 10?” for a rule inferred by the chat engine.

### Test a generalization

Start a blank session with `pulse --temporary` and enter the following.

```text
A robin is a bird. A robin can fly.
A crow is a bird. A crow can fly.
A penguin is a bird.
/patterns
/ask
Why?
no
Can a penguin fly?
```

Pulse can use two distinct examples to ask about a third member. An immediate “yes” or “no” after the hypothesis or its explanation creates a direct observation. The answer changes the exception count. A hypothesis does not certify a fact. `/review` advances review dates for due observations. The same bounded maintenance runs at startup. Review never adds evidence or changes a label.

## Plan a goal

```text
/goal publish
/needs publish <- verify
/needs verify <- build
/next
/done build
/done verify
/done publish
/goals
```

Pulse chooses the first unfinished prerequisite, explains its dependency chain and advances when you mark a step complete. Plans survive restarts. `/goal NAME` focuses or reopens a task. `/goals` lists tasks. The planner rejects cycles. It never runs shell commands or performs external actions. Task names include spaces and may contain up to 79 bytes.

## Inspect and teach

| Input | Examples |
| --- | --- |
| Bit or number sequences | `/bits 01010101`, `/series 2 4 8 16`, `What comes next 1, 4, 9, 16?` |
| Explicit label | `/teach cycle /bits 01` then `/bits 01010101` |
| Text or code | `/text A train crosses a bridge`, `/code def double(x): return x*2` |
| Small local files | `/inspect /path/to/input.wav`, `/bytes /path/to/sample.bin` |
| Image | `/teach sky /inspect /path/to/sky.png`, `/inspect /path/to/photo.jpg` on macOS |
| Raw color data | `/rgb /path/to/sample.rgb` for exactly 192 row-major RGB bytes |
| Label memory | `/labels`, `/unlabel ID` |

Use a single word for the label. File paths in the interactive prompt are literal, including spaces. Use absolute paths or paths relative to the current working directory. A tilde or a shell variable is not expanded. The file limit is 4 MiB. Text, code and raw byte analysis use the first 16 KiB. The native attention model sees the first 128 tokens from up to 4,096 bytes and approximates non-ASCII token boundaries. File contents are data only. Numeric series can have up to 128 values. The local prototype store holds up to 32 labels across formats. Each prototype is 67 bytes before metadata, database and runtime overhead.

Audio support covers the first two seconds of mono or stereo PCM WAV at 8–96 kHz, 8 or 16 bits. The program does not record a microphone, transcribe speech, identify songs or run code. Image and audio comparisons depend on your labeled examples. Photos with similar colors can match despite showing different objects. See [the design notes](DESIGN.md).

## Offline sources

Use `/search photosynthesis` to read previously collected public evidence in `~/Library/Application Support/Pulse/library.sqlite3`. Set `PULSE_ARCHIVE` to another compatible archive if needed. This lookup uses English search terms. Excerpts are unverified. Ordinary questions with a question mark can also consult the separate `/wiki` reading index. The earlier [Mac collector](BACKGROUND.md) is independent of terminal sessions and has its own network settings. The terminal makes no outbound research requests.

Run `make data && make terminal-study` from the source tree to install the optional verified bilingual database. The first target needs internet for any missing inputs. Try `/quran 2:153` for a reference or `/quran patience` for up to six phrase matches. The source text and Pickthall translation have [separate terms](../NOTICE.md). The `/quran` command uses direct lookup. Free-form model replies are unverified and may misquote sources.

## Test and measure

```sh
make terminal-check
python3 tools/benchmark_terminal.py
```

[Architecture and research](BRAIN.md) documents evaluation scope. To uninstall the program, remove only the installed `~/.local/bin/pulse` and `~/.local/bin/.pulse-receipt` from your account. Keep `~/.pulse-v2` if you want to preserve your memory and study pack.
