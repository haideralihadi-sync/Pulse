# Pulse Chat

`dist/Pulse-Chat.html` for the smallest browser build. `dist/Pulse.html` adds [Quran study](QURAN.md) and the four studio tools. `dist/Pulse-Pocket.html` includes the Arabic text, translation and cited answers in one smaller file. All three pages work offline and support [optional online research](RESEARCH.md). Use a full browser with JavaScript and WebAssembly enabled.

Pulse Chat is a small conversational learner. The C core starts with empty memory. It uses hand-written English patterns, learned word transitions, learned answer patterns, stored relations, bounded inference and arithmetic. All three browser editions add a neural character model trained from scratch and a personal layer that adapts locally. Pulse cannot reliably understand arbitrary prose, independently verify a claim, write general programs or provide general intelligence.

## Conversations to try

Send each line as a separate message. Change the examples to use your own subjects and values.

| Try | What to expect |
|---|---|
| “My name is Mira. I live in Lahore and my favorite color is blue.” → “What do you know about me?” | Recalls three facts. Start a new chat to check recall across conversations. |
| “What's my favourite colour?” → “Actually, it's green.” → “What color do I like?” | Updates the existing preference. |
| “Pip is a canary. A canary is a bird. A bird can fly.” → “What can Pip do?” → “Why?” | Follows the class chain and shows the premises. |
| “My keys are in the bag. The bag is in the car.” → “Where are my keys?” | Combines locations. Update the second location to change the next answer. |
| “What is the station code?” → “Answer: North Gate” → “What is the station code?” | Learns your answer when it previously had none. |
| “Ride 2 = 9. Ride 4 = 15. Ride 6 = 21.” → “What is Ride 10?” | Infers 33 from three consistent examples. |
| “Actually, it is 34.” → “What is Ride 12?” | Remembers the correction. The rule now fails its consistency check, so Pulse withholds a prediction. |
| “What is 15% of 240?” → “Double it” → “Add 5 to that” | Calculates 36, 72 and 77 using the previous result. |
| “I like jasmine tea.” → type “like ja” | Offers a learned completion. Tap it or press Tab. |
| “Teach greet Mira = Welcome, Mira” → “Teach greet Noor = Welcome, Noor” → “Greet Ada?” → “Why?” | Produces a reply for Ada using both examples, then shows the evidence. |
| “Teach atlas launch checklist = Review the map first” → “Checklist for atlas launch?” | Suggests a related answer. Review and send the proposed wording to teach the new question. Browser only. |
| “Remember We walk through green fields” → “Remember They walk through quiet streets” → “Draft a sentence about fields” | Combines learned word sequences into “They walk through green fields.” Browser only. |

## How learning works

- **Local adaptation.** On ordinary turns, a fixed-size table learns which words follow other words in the user's messages. Frequent and recent transitions get priority. A short hash represents the preceding token. Hash collisions and eviction can cause poor suggestions. The assistant's replies never train the model.
- **Learned replies.** Two or more taught answers can establish a shared response with a single variable word. Every matching example has to copy that word into the same answer frame. Directly taught answers take priority. “Why?” shows up to five examples. Correct a prediction with “Actually, it is …”. The next query recomputes the pattern from the current evidence.
- **Personal language layer.** The browser adjusts 4,096 signed byte weights using quantized updates from next-character prediction errors. Features combine one, two and four prior characters with each candidate. The weights shift scores from the eight-character base model. The layer adapts to ordinary user messages, even those the grammar misses. Unsupported characters, collisions and short context limit its accuracy. Study searches, draft requests, filtered messages and rejected turns are excluded. The base weights and Quran text stay fixed.
- **Reworded questions.** Browser chat compares unrecognized input to stored questions and notes using weighted token overlap. It needs two shared terms, a sufficiently high score and a clear lead. “Possible match” can still be wrong. Use the confirmation control to prepare an editable answer.
- **Drafts.** Ask for “Draft a sentence” with an optional “about …” topic. A bounded search through adjacent words in notes and taught answers combines transition counts with your personalized model's scores. It rejects existing sentences and needs a new path containing the topic. A new combination may be awkward or factually wrong. It is never saved automatically.
- **Knowledge.** Recognized assertions become keyed facts, locations, category membership, abilities and direct answers. The engine also accepts “Teach question = answer” and “Remember …” for short notes. It recognizes a limited vocabulary of question forms, spelling variants and one-edit typos. Unsupported wording can be missed or misunderstood. Review the memory panel for what was actually saved.
- **Open questions.** Up to three unanswered questions share space with the facts. “Ask me something” brings up a recurring gap. Answer in the panel or use “Answer: …”. New facts can replace open questions. When all slots contain learned items, delete an item to make space. Existing facts are still editable. In a multi-fact message, earlier clauses may be saved before a later clause hits capacity.
- **Inference.** Location and category links are followed for up to five steps with cycle detection. “Why?” shows the last reasoning path. Generalizations such as “a bird can fly” can have exceptions. The engine only knows the premises you supply.
- **Pattern induction.** A named series with integer inputs and outputs from −9,999 to 9,999 can establish a linear relationship. Two points propose a slope. A third point and all subsequent matching entries must agree. Predictions require an integer result within range. Changes to the examples are checked on the next query. Many mathematical rules can fit a finite sample, so the result is a hypothesis.
- **Calculator.** Supports addition, subtraction, multiplication, division, parentheses and percentages with fixed-point hundredths up to ±100,000. Multiplication and division round intermediate results. For approximate arithmetic only.
- **Limits.** Added examples can improve personal recall. Automatic learning does not guarantee better answers on every turn. Web lessons train a separate model for finding relevant sources. Pulse cannot rewrite its code or acquire general-purpose reasoning abilities. No claim of AGI or equivalence to a large language model is intended.

## Learning from public sources

All editions have a **Learn** control beside the web switch. Leave the starting topic blank to let Pulse choose. Saved links, repeated terms and your ratings guide later searches. The [research guide](RESEARCH.md#self-learning) explains how to browse older lessons. **Forget topic** removes the browser revisions of one topic. **Clear saved topics** clears the browser archive. The independent [Mac worker](BACKGROUND.md) has its own database, accessible through a private launcher. Use **Pause on Mac** to pause it.

## Memory and control

**New chat** clears the visible transcript and follow-up context and turns off online search. The personal model, saved research, self-learning library and Quran relevance ratings persist separately. **Manage memory → Saved research** lets you clear the research store and ratings. The browser export excludes these stores. Learned memory stays. The browser shows up to 48 recent message bubbles. It persists structured items, word transitions, a message counter and personal weights without serializing the whole conversation. Some messages can still appear verbatim as facts, notes, open questions or words. The 8,103-byte standard export remains compatible with native chat. Browser-only personal weights are stored separately on this device and rebuilt from retained items after importing, editing, correcting or forgetting. This loses adaptation from earlier unsaved turns.

**Manage memory** opens the item list. On a phone, tap the layers icon. Select an item to answer it, correct it or forget it. You can also say “Forget my favorite color” or “Forget that”. Forgetting clears word completions and the visible thread. Editing or replacing an item may clear learned completions to avoid suggesting stale values. **Erase memory** clears the current chat model and its saved web data, including the self-learning library. The browser activity counter remains. The independent Mac archive and its schedule are unaffected. It leaves studio data and previously exported files alone.

**Temporary** starts a blank model isolated from saved memory. It learns in memory only until you leave temporary mode. You can explicitly export a temporary model. The native CLI runs in memory if no file path is supplied.

Avoid entering secrets. A few common secret-related phrases skip learning, but detection is incomplete. Storage and exports are unencrypted. Keep backups private. Browsers can restrict or discard local storage, especially for local files. Pages opened from different paths can have separate storage. Use one active writer and export before switching pages or devices.

## Native builds

Run these commands in the project directory using Make and a C99 compiler.

```sh
make chat
build/pulse-chat personal.mchat
build/pulse-chat-small tiny.mchat
```

Use separate files for each profile. The browser reads and writes standard-profile chat snapshots. Native commands include `/memory`, `/new`, `/complete like ja` and `/quit`. A save path enables local persistence after turns. Invalid or incompatible files are rejected.

For firmware, compile [src/chat.c](../src/chat.c) with [include/pulse_chat.h](../include/pulse_chat.h) and your own input/output loop. [examples/chat_device.c](../examples/chat_device.c) demonstrates static allocation. Define `PULSE_SMALL` for all translation units of a small build. The chat core does not require the studio, heap, operating system, file system or network. Pass initialized structures to the API and serialize access when sharing a model between tasks.

## Resource measurements

| Component | Small | Standard |
|---|---:|---:|
| Persistent chat state in RAM | 1,971 B | 8,091 B |
| Snapshot including header | 1,983 B | 8,103 B |
| Session context | 56 B | 72 B |
| Reply buffer and metadata | 579 B | 579 B |
| Memory slots / learned transitions | 12 / 30 | 44 / 48 |
| Maximum key / value bytes | 39 / 71 | 55 / 103 |
| Cortex-M4 core program and constants | 19,691 B | 19,675 B |

Allow additional RAM for an input line of up to 383 bytes plus its terminator, the call stack, the host application and optional snapshot buffers. Native measurements use Apple Clang 21 on an Intel Mac and a Thumb Cortex-M4 cross-build with `-Oz`. The ARM objects had no unresolved symbols. Hardware stack high-water marks and physical device performance have not been measured.

The standalone HTML page is about 197 KiB on disk, including the 7,632-byte base model. Chat uses one fixed 64 KiB WebAssembly page. [Inspect](INSPECT.md) creates another 64 KiB page on first analysis. Personal weights occupy an additional 4 KiB in memory per active profile. Temporary mode creates a second instance. Browser, JavaScript and graphics memory are additional. For the lowest RAM use, embed the native core.

## Verification

```sh
make chat-test
make chat-check
make arm
make web ZIG=/path/to/zig
make webtest ZIG=/path/to/zig
```

The first two targets exercise both profiles, including learning, correction, forgetting, restart, circular facts, arithmetic limits, conflicting observations, invalid snapshots and 5,000 deterministic stress inputs. The sanitizer target requires AddressSanitizer and UndefinedBehaviorSanitizer. See [tests/chat.c](../tests/chat.c).

One standard native run averaged about 1.5 microseconds per turn for a repeated short two-fact inference, excluding file I/O. This is a narrow CPU benchmark. It does not measure open-ended conversation quality or device latency.

The web build uses Python 3 and Zig 0.13.0. Browser tests use Node, Playwright and Chromium. [tests/chat-browser.cjs](../tests/chat-browser.cjs) covers offline layouts, temporary memory isolation, learned completions, corrections, import and export, native interchange and erasure. Distribution pages contain their runtime code and require no build tools to use.
