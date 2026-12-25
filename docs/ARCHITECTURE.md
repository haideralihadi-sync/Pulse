# Architecture

```mermaid
flowchart LR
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

## Two data paths

A message is processed locally. The browser can train completion weights, apply a learned rule, search a study pack or retrieve earlier evidence. The separate chat web switch allows unanswered public questions to reach external providers. Personal chat transcripts have no upload route on the sync host.

An independent researcher selects a topic from article links and saved evidence. Only accepted source excerpts enter the archive. A lesson contains its term, collection time, parent topic, follow-up candidates and source titles, HTTPS links and excerpts. Excerpts are displayed with their provenance. A phone pulls pages by increasing server ID and advances its cursor only after IndexedDB commits. Replaying a page uses the same time and term keys. SQLite records on a Mac and on a separate host can be migrated explicitly.

## Resource boundaries

The native engine has two compile-time memory profiles. The browser stores recent topic vectors in a bounded working set, then searches older records on disk. The web app cache stores the interface. IndexedDB stores evidence. Neither store removes the need to back up important lessons. Background scheduling, the browser, network buffers and operating system require more memory than the model weights alone.
