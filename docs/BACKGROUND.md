# Pulse on this Mac

The Mac installation gives Pulse two independent jobs. One periodically collects public evidence and exits. A second job opens the local archive when you use Pulse and exits after about 15 idle seconds. macOS holds the local socket between requests. Closing every browser window leaves the schedule in place.

## Open Pulse

Open one of these private launchers under `~/Library/Application Support/Pulse/`. They connect to the same archive and share the browser profile at one local address.

| Launcher | App loaded | Included |
|---|---:|---|
| Pulse Mini.html | 164 KiB | Chat, research and saved lessons |
| Pulse Pocket.html | 888 KiB | Adds the numbered Arabic and English Quran and cited study notes |
| Open Pulse.html | 2.25 MiB | Adds word study, the reader and the learning studio |

Keep these launchers private. Each contains a local access key. Use a launcher again if a bookmark loses its session. The distribution files in `dist/` are standalone browser editions without the Mac connection. The portable source kit excludes machine credentials and learned data. A browser can give a local file and the Mac app different storage. To move your existing personal chat facts use **Manage memory → Export** in the original page and **Import** in the new page. Import replaces the destination chat facts. Browser archives and personal word weights stay in their original profile.

Choose **Learn → On this Mac** to check the latest lesson, refresh, pause or resume. There is no need to start the separate **In this tab** session. Use **Mac archive → Browse** to page through lessons or type a topic first. Expand a result for its sources, then choose **View in chat**. Ordinary questions that the personal model cannot answer can retrieve local evidence automatically. Mac archive reads require the local reader even without internet. Temporary chat cannot consult or change the archive. Starting a new chat or disabling chat web search leaves the independent Mac schedule alone.

## What keeps running

The per-user [launch agents](https://developer.apple.com/library/archive/documentation/MacOSX/Conceptual/BPSystemStartup/Chapters/CreatingLaunchdJobs.html) run under your account. The researcher checks at login and on one-minute intervals. It skips work already claimed for an interval. The Mac must be logged in, awake and connected to research. No settings are changed to prevent sleep. Missed intervals do not produce a burst of requests when the computer wakes. Logout, sleep, power loss, provider outages and connection failures interrupt collection. A continuously powered, online host is necessary for uninterrupted operation.

There is no Pulse daily search cap. Each normal tick chooses one subject from a persistent queue of article links or samples a fresh public page. The worker asks English Wikipedia for extracts and related links. About once every two hours it also tries [Mwmbl](https://developer.mwmbl.org/), whose anonymous access has a monthly allowance shared by IP. The [Wikimedia API policy](https://foundation.wikimedia.org/wiki/Policy:Wikimedia_Foundation_API_Usage_Guidelines) and other provider limits still apply. The worker keeps retry deadlines in SQLite, respects server delays and slows down after failures. A pause cannot undo an already transmitted request.

The worker sends only public topic queries, network metadata and its program identification. It has no chat input. It cannot execute retrieved instructions, open arbitrary result links, modify Quran data or send personal files. Background subjects can include material you did not choose. Source excerpts can be wrong or outdated. They are labeled as unverified in Pulse.

## Learning and storage

A 512-byte array tracks term frequencies using hashed bins. A new lesson updates each occupied bin once. When a counter saturates, the worker rescales counts so the model can keep adapting. Rare terms and links from multiple lessons raise the priority of new topics. Hash collisions can affect the order. The worker keeps a persistent queue and a separate SQLite full-text index. Questions retrieve a small candidate set for the browser classifier. The frequency model, the search index and the evidence have different roles.

The SQLite archive keeps source excerpts, links, timestamps, parent terms and changed revisions. An identical recheck avoids duplicating the latest record. No age, topic-count or daily rule deletes Mac lessons. **Clear saved topics** and **Erase memory** affect browser storage and leave this Mac archive in place. Ordinary chat memory and the manual web result cache remain bounded. Browser-only self-learning uses IndexedDB and is subject to the browser's storage and eviction rules.

Unlimited knowledge cannot fit permanently in fixed storage. The archive grows with new evidence. A full disk or lost files can prevent saving or destroy lessons. Back up important data to a different device. The archive is unencrypted. The Python interpreter, network stack and browser use megabytes while active. There is no continuously resident Pulse worker required between jobs.

## Install, check or remove

On macOS with the system Python 3 tools, use the following commands from the source kit root. Installation registers `local.pulse.learner` and `local.pulse.reader` in your own `~/Library/LaunchAgents`. Running install again replaces the application files and refreshes the registered jobs while preserving the archive, port, key and pause setting. No administrator account is needed.

```sh
/usr/bin/python3 -I -B mac/setup.py install
/usr/bin/python3 -I -B mac/pulse.py status
/usr/bin/python3 -I -B mac/pulse.py search photosynthesis
```

To pause collection, make a consistent database backup, and resume, run the following individually. The backup command prints the new file path. Copy it somewhere safe.

```sh
/usr/bin/python3 -I -B mac/pulse.py pause
/usr/bin/python3 -I -B mac/pulse.py backup
/usr/bin/python3 -I -B mac/pulse.py resume
```

To disable both jobs and remove their launch registrations, run the command below. It leaves the database and private application files intact. The launchers need the reader installed to work.

```sh
/usr/bin/python3 -I -B mac/setup.py remove
```

The installed files, `library.sqlite3`, and both error logs live in `~/Library/Application Support/Pulse/`. The reader binds only to IPv4 loopback. It checks host, same-origin requests and a private token for every archive operation. It exposes the app pages and the fixed archive operations without serving filesystem paths. The Mac archive retains no question logs. Normal browser chat memory can still record questions.

The offline tests in [tests/background.py](../tests/background.py) simulate 125 accepted topics, clock changes, restarts, delayed services, index integrity, pause and revisions. [tests/archive.cjs](../tests/archive.cjs) checks 155 accepted browser lessons. The optional `node tests/mac-live.cjs` expects a working installed Mac launcher and a saved photosynthesis lesson. It blocks public HTTPS requests in the browser and checks all three launchers, the local reader and access controls.

## Migrating an earlier installation

If Mote is installed and Pulse has never been installed, run `/usr/bin/python3 -I -B mac/upgrade.py` after building the complete editions. This retires the two verified Mote jobs, copies the archive with SQLite backup, checks its integrity and starts Pulse on the same loopback port. The previous directory is preserved. Use the new Pulse launchers.
