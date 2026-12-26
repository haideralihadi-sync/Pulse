# Contributing to Pulse

Pulse welcomes small, testable improvements. Use the bug form for failures and the proposal form for behavior changes. Search open issues before starting a large feature.

## A first patch

1. Fork Pulse, clone your fork and branch from main with `git switch -c fix/short-description`.
2. Reproduce the behavior in a test using invented data. Useful starting points include [native chat](tests/chat.c), [archive retention](tests/archive.cjs) and [scheduled learning](tests/background.py).
3. Make a focused change. Keep the C API portable, avoid adding dependencies to local chat and explain changes to saved formats or network traffic.
4. Run the relevant checks below. Include the commands, result and any platform you could not test in your pull request.
5. Open the pull request against main. A maintainer reviews the change and its tests. Address feedback on the same branch. Patches are contributed under the project's license.

## Checks

| Area | Command |
| --- | --- |
| Pulse 3 terminal | `make terminal-check` with SQLite 3.38+ and Python 3.9+ |
| Local generation transport and cleanup | `python3 -B tests/generation.py build/pulse-terminal` with Unix sockets available |
| Candidate architecture search | [Local experiment](docs/PULSE-3.md) using `make evolve` and cached public data |
| Colab client fixtures without Google access | `python3 -B tests/colab.py` |
| Compiled reader evaluation with the verified Stanford dev set | `make evaluate-reader` |
| Training fixtures and supervised improvement | With [NumPy installed](docs/READER.md), run `python3 -B tests/reader.py` and `make improve-reader` |
| Sensor driver and feature encoders | `make sense-test` and optionally `make sense-arm` |
| Inspector and format model | `make mini && node tests/sense.cjs && node tools/train_route.cjs --check` |
| Portable chat and its small profile | `make chat-test` |
| Research scheduler with fake services | `make background-test` |
| Download retries and checksums without network access | `python3 -B tests/fetch_data.py` |
| Native engines, CLI and sanitizers | `make data && make check` |
| Browser and reference tests | `make data && make webtest` |
| Sync, paging and offline mobile relaunch | `npm run test:cloud` |

The terminal build needs only a C99 compiler, SQLite development headers, Python and Make. For all browser editions use Node 24, Python 3.9 or newer, Make, a C99 compiler and Zig 0.13.0. Install browser dependencies with `npm ci --ignore-scripts` and `npx playwright install chromium`. On Linux the browser may need OS libraries. The CI workflow installs them. Character model training needs NumPy. The format classifier trains with Node alone. Normal tests use simulated research services. Tests ending in `-live.cjs` are opt-in integration checks with their own prerequisites.

## Review expectations

- Preserve the two fixed-memory profiles and measure the effect of changes on storage and accuracy. For evaluation, separate training inputs from held-out examples.
- Use plain text for untrusted excerpts. Keep queries, secrets, saved chats and device identifiers out of tests and diagnostics.
- Include the exact surah and ayah references for study notes. Explain the reasoning and distinguish interpretation from quotation. Keep upstream bytes unchanged.
- Use the repository's EditorConfig and existing naming conventions. Keep generated HTML, local credentials and database dumps out of Git.
- When changing the sync protocol, test duplicate delivery, an interrupted transfer, offline restart and upgrade from an earlier database.

Maintainers update VERSION, package metadata and CHANGELOG together. Build from a clean checkout, check the portable zip, tag the tested commit and publish checksums with release files.
