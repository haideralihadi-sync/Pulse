# Architecture

## Native terminal in v3

```mermaid
flowchart LR
  Command[Terminal input] --> Dispatch[Local dispatcher]
  Dispatch --> Graph[Observations and evidence paths]
  Dispatch --> Personal[Variable-order predictor and corrections]
  Personal --> Store
  Dispatch --> Generate[Pulse character GRU]
  Generate --> Adapt[Train decoder and test residual blocks]
  Adapt --> Store
  Reader --> Generate
  Dispatch --> Compare[Temporary order graph and proofs]
  Dispatch --> Reader[Shared ranker and selected specialist]
  Index[(Optional public index)] --> Reader
  Reader --> Check[Verifier and term memory]
  Check --> Outcome[Quote or abstain]
  Dispatch --> Goal[Prerequisite planner]
  Dispatch --> Chat[In-memory C99 chat]
  Dispatch --> Sense[Format and sample encoders]
  Graph --> Store[(Private SQLite)]
  Goal --> Store
  Chat --> Store
  Sense --> Store
  Graph --> Questions[Hypotheses and active questions]
  Dispatch --> Archive[(Local research, read only)]
  Dispatch --> Study[(Optional verified verses, read only)]
```

The [terminal](../src/terminal) commits storage changes before any optional generation. It communicates with a local model over a Unix socket. See the [Pulse 3 architecture and evaluation](PULSE-3.md). See the [2.5 architecture review and self-improvement experiment](ARCHITECTURE-2.5.md), [terminal manual](TERMINAL.md) and [research notes](BRAIN.md).

## Earlier browser editions

```mermaid
flowchart LR
  Sample[Selected file, clip or paste] --> Router[Format checks and learned attention]
  Router --> Sense[C99 feature encoder]
  Driver[Board driver] --> Sense
  Sense --> Decision[Match or abstain]
  Decision --> Teach[Explicit teaching]
  Teach --> Labels[(Local prototypes)]
  Labels --> Decision
  Input[Message] --> Core[C99 chat via WebAssembly]
  Core --> Local[Personal memory]
  Core --> Lookup[Local lesson matching]
  Lookup --> Archive[(IndexedDB)]
  Input --> Study[Optional study data]
  Web[Public research sources] --> Desktop[Mac worker]
  Desktop --> SQLite[(Local SQLite)]
  SQLite --> Reader[Loopback reader]
  Reader --> Lookup
  Web --> Host[Optional always-on collector]
  Host --> History[(Host SQLite)]
  History --> Feed[Authenticated lesson pages]
  Feed --> Archive
```

## Data paths

[Inspect](INSPECT.md) accepts a bounded local sample. The [format model](../web/route.js) chooses among prose and five code or structured formats. Image dimensions and audio headers are checked before decoding. The [C99 encoder](../src/sense.c) makes a 64-byte vector. Learning updates a single label in the matching format. The inspector has no web search or tool execution path. A browser device hint affects file limits. Boards explicitly supply their memory budget, input format and read callback.

A message is processed locally. The browser can train completion weights, apply a learned rule, search a study pack or retrieve earlier evidence. The separate chat web switch allows unanswered public questions to reach external providers. Personal chat transcripts have no upload route on the sync host.

An independent researcher selects a topic from article links and saved evidence. Only accepted source excerpts enter the archive. A lesson contains its term, collection time, parent topic, follow-up candidates and source titles, HTTPS links and excerpts. Excerpts are displayed with their provenance. A phone pulls pages by increasing server ID and advances its cursor only after IndexedDB commits. Replaying a page uses the same time and term keys. SQLite records on a Mac and on a separate host can be migrated explicitly.

## Resource boundaries

The native engine has two compile-time memory profiles. The browser stores recent topic vectors in a bounded working set, then searches older records on disk. The web app cache stores the interface. IndexedDB stores evidence. Neither store removes the need to back up important lessons. Background scheduling, the browser, network buffers and operating system require more memory than the model weights alone.
