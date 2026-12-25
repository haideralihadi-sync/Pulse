# Asking Pulse questions

Start with `dist/Pulse-Pocket.html`. The entire app is a single file. Open it in a modern browser with JavaScript, WebAssembly and gzip DecompressionStream. It starts offline. You can transfer the HTML file to another device. Browser storage stays on the original device.

| Edition | File size, approximately | Included |
|---|---:|---|
| `dist/Pulse-Pocket.html` | 921 KiB | Offline Quran answers, all numbered ayahs in Arabic and English, chat and optional web research |
| `dist/Pulse.html` | 2.29 MiB | Everything in Pocket plus word glosses, morphology, syntax links, practice and the learning studio |
| `dist/Pulse-Chat.html` | 197 KiB | Chat, local calculations, unit conversion and optional web research. Quran data is excluded. |

These sizes describe files on disk. The browser and decompressed indexes use additional megabytes of memory. A 7,632-byte character predictor alone cannot store and retrieve the full edition. Only the browser builds have these research tools. The native C chat library remains usable without browser or network support.

## Self-learning

For research with the app closed, see [Pulse on this Mac](BACKGROUND.md). The installed worker has an independent schedule, durable SQLite archive, pause button and compact launcher. The instructions below control the separate, portable browser session.

1. Open **Learn** beside the web switch. Leave the starting topic blank so Pulse chooses one, or enter a short public topic such as `photosynthesis`. Use up to six words with letters, short numbers, spaces or hyphens. Keep private information out.
2. Choose **3 topics** for a short trial, **6 topics**, **12 topics** or **Ongoing**. Select **Start learning**. This gives the session permission to send research topics to [Mwmbl](https://developer.mwmbl.org/) and Wikipedia. They see the search terms and your IP address. The learner does not read your chat history, saved facts or open questions. The separate chat web switch stays in its previous state.
3. Close the panel to chat while Pulse works. The line below the message box shows the current activity. Select it to see the next topic, its origin, the number of searches and saved links. **Helpful** favors related searches. **Less like this** skips that lesson when choosing branches. Both affect the ranking of future answers. Select a rating again to remove it.
4. Try **Pause**, disconnect and ask “Which process converts light energy into chemical energy?” after studying photosynthesis. Look for **From self-learning**, the matching words and a linked excerpt. **More sources** expands the other excerpts. Related lessons open locally. **Search again** explicitly requests fresh research through the chat web switch.
5. Ask “What have you learned online?” to reopen the panel. **Browse** shows older evidence. Use the search field to filter lessons. **Forget topic** stops this tab and removes that topic’s browser versions. **Clear saved topics** removes the browser library. Earlier chat messages may still display copies until you start a new chat. A future search can discover the same subject again.

### How topics are chosen

The first topic can come from 32 built-in starters or a previous lesson. Pulse uses [Wikipedia article links](https://www.mediawiki.org/wiki/API:Links) whose terms also appear in retrieved text, plus terms shared by excerpts on different domains. It discards malformed topics and likely instructions. It never runs remote code or automatically opens a result URL. The queue favors useful feedback, underrepresented terms, new evidence and links suggested along different paths. In ongoing mode it periodically tries a fresh subject. Excerpts and links can still be misleading. They have no authority to edit study notes, personal memory or the Quran.

### What changes on the device

[The classifier](../web/learn.js) learns one 512-byte vector per topic. It encodes terms from the topic name, source titles and excerpt bodies, averaging the source vectors incrementally. At query time, rare matching terms and coverage of the query by a single passage have more influence. A separate spelling check prevents a hash collision alone from counting as evidence. A topic name or multiple matching terms can retrieve a lesson. Close ties without an exact match are rejected. Pulse puts the excerpt with the most matching terms first. It can miss synonyms or retrieve a related passage that fails to answer the question. This is supervised topic matching using search results as examples. It cannot establish factual truth, produce a new general language model or guarantee improvement with each search.

The fast browser cache holds up to 24 topics and 48 KiB of UTF-8 JSON. Recent model weights use up to 12 KiB. New accepted lessons go into a separate indexed browser archive before older topics leave the cache. Older lessons remain available for local retrieval and browsing. Chat scores a small group of candidates on demand. Browser objects, the index, extra temporary weights and archived evidence require additional space. A full archive pauses new learning. Browser storage can be evicted or cleared, particularly for local files. Use the same browser profile and file path. These records are unencrypted and excluded from chat exports.

### When it runs

Ongoing mode starts with three topics, then checks about every minute. The number of searches today is informational. Pulse has no daily cutoff. Ongoing sessions normally use Wikipedia and occasionally add Mwmbl after the initial burst. Short sessions use both and stop after the selected number of successful topics. Provider limits still apply.

A hidden tab or lost connection suspends work. Returning to the tab or reconnecting lets the session continue. Unavailable services trigger increasing retry delays of up to an hour. **Pause** cancels a running search and stops the schedule. Starting again begins a new session with the existing library. New chat, reload, closing the page or switching to temporary mode ends the session. These browser controls leave the separately installed Mac worker running. New web research requires a connection, while stored lessons remain available offline.

## Offline Quran answers

Click **Quran** in the message box to keep your questions in Quran mode. Turn it off when you want to resume general chat. A question explicitly mentioning the Quran, an ayah or a surah also works in ordinary chat. Try these messages one at a time.

| Message | Expected behavior |
|---|---|
| What does the Quran say about patience and prayer? | Read notes on 2:153 and 2:45. Tap either citation to verify it. |
| What about justice? | Follow up with another topic. **Helpful** and **Less relevant** reorder evidence for the same normalized topic on this device. |
| Explain 94:5–6 | Select the two numbered ayahs. A note can cite other verses when needed for context. |
| Compare 2:45 and 2:153 | Inspect shared English terms and, in the full edition, common Arabic roots. |
| Explain 55:14 | See the recorded translation and related wording in other surahs, including 15:26. |
| How many times is Moses mentioned in the Quran? | Count exact normalized word occurrences and the number of ayahs containing them in the English translation. |
| How many ayahs are in Surah Al-Baqarah? | Count the verses in that chapter of this edition. |
| What does the root رحم mean in the Quran? | In the full edition, compare the attested contextual glosses and word locations. |
| What does the Quran say about Bitcoin? | Expect no verified direct answer. |

Use **Read in context** to see adjacent verses in the same surah. **More ayahs** shows the next matches. The full edition opens the word reader for a bare reference such as `2:255` or `37:130:3`. Use `Explain 2:255` to get an answer in chat. Pocket supports chapter and verse numbers. Use the full edition for word numbers. Arabic-Indic digits are supported. Most question patterns and all explanations are in English.

### How the answers are made

The application keeps separate kinds of evidence.

- **Study paraphrase** draws from [135 original study notes](../data/answers.tsv) covering 185 distinct verse positions. Each note has a list of references and topic words. Pulse selects and combines these notes at query time, weighting less common terms more heavily and favoring coverage of the requested concepts. The notes were written against the source passages during development. They have not received independent scholarly review.
- **Pickthall translation** comes directly from the numbered edition. Pulse can search all 6,236 verses and return source text when there is no prepared explanation. Terms can be ambiguous. A matching passage alone may not answer the question.
- **Text comparison** and **Parallel wording** report observed word overlaps. For cross-surah comparisons the app builds a word index from the translation, gives rarer shared terms greater weight, and discounts very long verses. It avoids presenting a shared English word as proof of a shared Arabic concept. Some verses have no close match.
- **Contextual word gloss** uses the recorded word annotations in the full edition. A root can appear in words with different senses. Counts of words in the Arabic scripture and English translation are separate. Normalization removes Arabic vowel marks and folds some letter variants. It does not split attached particles for the whole-word counter.

The source texts are the [Tanzil](http://tanzil.info) Uthmani edition and Pickthall translation included with the [Quranic Arabic Corpus data](https://github.com/kaisdukes/quranic-corpus-api/tree/17a9062416eccc332111ef3e84f74072d709e187/src/main/resources/data). See [QURAN.md](QURAN.md) for editions, credits and training. Verification checks address validity and exact text recovery. It cannot establish that an explanation is definitive or that every query has the intended interpretation. Consult qualified scholars for religious rulings.

### Local improvement

Pulse keeps up to 32 relevance ratings. The key is a short normalized topic and a verse reference. Ratings can change the order of relevant passages. They cannot create a new citation, rewrite translations or override a direct reference. Chat facts, the personal character model, ratings and saved search excerpts have different jobs. The [chat guide](CHAT.md) explains how examples and corrections affect future replies. This system does not train a general language model on every website or independently improve its own code.

## Optional live research

Click **Web off**, then **Enable for chat**. Ask “What is photosynthesis?” or type `Search the web for photosynthesis`. The latter offers to enable search if needed and displays the terms. In automatic mode Pulse can search when personal recall, local reasoning and arithmetic do not answer a question. Quran questions stay in the local study path unless you explicitly request an online search. Turn off Quran mode to ask general questions.

The app runs two read-only searches in parallel. [Mwmbl](https://developer.mwmbl.org/) searches its web index. [Wikipedia](https://www.mediawiki.org/wiki/Manual:CORS) supplies introductory extracts in Arabic or English. No API key, account, backend or package installation is required by this build. The providers can impose limits, change their services or be unavailable. The app cannot search every site, access private pages or guarantee up-to-date results. Its links are search excerpts and may be incomplete, stale or misleading. Open the cited sources to check important claims.

- The tool uses words from the current question. A provider receives the search terms and the device’s IP address. Pulse does not attach stored facts, files, credentials, generated answers or chat history. A basic filter skips some private-looking queries. It cannot recognize every kind of sensitive information. Keep private matters offline.
- **Web on** turns off chat search and pauses any running learner. During an independent learning session, **Chat web off** means ordinary questions stay local. **New chat**, reloading and changing modes into or out of **Temporary** also reset web access. Temporary chats cannot search the web or use saved research. **Stop** cancels a pending task. A search already sent cannot be recalled.
- Each result links to a source. Pulse favors different hosts and overlapping query terms. It may point out words repeated across sources. Repetition cannot verify factual accuracy. Web results never become Quran commentary or instructions to execute.
- Up to 12 searches with a combined cache limit of 24 KiB in UTF-8 JSON are kept locally. The saved excerpts include timestamps and source URLs. An equivalent question can retrieve these results offline. **Forget search** removes a saved result. **Manage memory → Saved research** allows review and clearing. Ordinary unanswered questions may also appear in chat memory and its learned word patterns. **Erase memory** clears the current browser profile’s chat and research. The Mac archive remains separate. Storage is unencrypted. The native chat export excludes search results and ratings.
- The tool can calculate, convert common units, retrieve verses and search those public indexes. Try `convert 2 km to m`, `68 F to C` or `15% of 240`. It has no shell access. Downloaded content is displayed as text and cannot invoke tools or change the application.

## Rebuild and test

Use the commands in [NATIVE.md](NATIVE.md). [Self-learning tests](../tests/learning.cjs) simulate activity past the old limit, rollover, provider outages, hidden tabs, ranking, isolation and deletion. For an optional live three-topic trial run `node tests/learn-live.cjs`. It sends “photosynthesis” and two follow-up searches, then reloads offline and asks a differently worded question. The browser tests exercise all 6,236 reference lookups, sample questions, ratings, temporary mode, cancellation and search-provider failures. Test data is served locally for the network cases in the standard suite. For an optional live integration check with Playwright and Chromium, run `node tests/research-live.cjs`. It submits the public search term “photosynthesis”, checks for linked results, switches Chromium offline and asks the same question again. Use `python3 tools/bundle.py` to rebuild the kit after rebuilding the HTML pages.
