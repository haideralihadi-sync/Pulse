# Inspect and teach

All three browser editions of Pulse 1.5 include **Inspect**. It works offline in a browser capable of WebAssembly. The native library can run without a browser.

## Learn a new pattern

1. Select **Inspect** in the top bar. Paste `2, 4, 8, 16` and choose **Inspect sample**. A constant ratio suggests 32 as a possible continuation.
2. Enter `doubling` in the label field and choose **Teach**. Paste `3, 6, 12, 24` and inspect it. The normalized shape should match.
3. Teach a different pattern under a different name. Short distances mean similar features. Pulse declines a distant match or a near tie. Two examples with the same label and format update a single prototype.
4. Choose **Show result in chat** for a local summary. Use **Learned labels** to remove a class. Reusing a label in a second format links the two names. A sound alone cannot teach the appearance of its source.

### Chat shortcuts

| Message | Result |
| --- | --- |
| `/device` | Report browser hints and the file budget |
| `/inspect` | Open the local file picker panel |
| `/inspect def square(x): return x*x` | Guess the format and count lexical features |
| `/bits 0100000101000010` | Count bits and show printable ASCII when possible |
| `/series 1, 1, 2, 3, 5, 8` | Suggest 13 using the sum of the last two |
| `/bytes abc` | Inspect the UTF-8 byte distribution |
| `/code const f = x => x + 1` | Choose code features even if format detection is uncertain |

Number predictions check repeated periods up to 128, differences, ratios, last-two sums and second differences. A finite sequence admits many continuations. **Auto-detect** treats isolated zeroes and ones as bits. Choose **Numbers** for a numeric sequence of those values. Switch back to **Auto-detect** to decode a photo or WAV after a manual text mode.

## Supported inputs

| Input | What Pulse measures | Boundary |
| --- | --- | --- |
| PNG or JPEG | Dimensions, average color, brightness, local color and edge differences | One frame resized to 8 × 8. Similarity can miss object identity. |
| Voice, music or other PCM WAV | Level, sign changes, differences at 15 sample lags in each of four windows | First two seconds, 8–96 kHz mono or stereo, 8 or 16 bits, converted to unsigned 8 kHz mono. No speech transcription or song recognition. |
| Text and code | Likely format, word-like tokens, line and keyword counts, byte features | First 16 KiB of UTF-8. The format model reads at most 128 tokens from the first 4,096 UTF-16 code units. Counts can include comments and strings. |
| Raw bytes | Histogram, entropy estimate, first eight bytes and adjacent byte features | First 16 KiB. No execution, disassembly or file safety verdict. |
| Bits and numeric traces | Density or range, normalized shape and simple continuations | Small inputs only. Decimal magnitude at most 10¹². Normalization loses absolute scale. |

Supported browsers show **Record 2 s**. Only choose this when you want to sample a sound and have permission to record. Allow the browser microphone prompt. Cancel or close the inspector to stop early. Hiding the page stops capture too. The signal stays in the local browser. A denied permission, unsupported recording format or unavailable input leaves file inspection available.

The small profile uses a 1 MiB file limit and about 4 megapixels for images. The standard profile permits 4 MiB and about 16 megapixels. Missing thread count, two or fewer reported threads or at most 2 GiB of reported memory selects the smaller limit. Browser reports can be rounded or unavailable. Decoders and the browser itself use more memory. Try a smaller image if decoding fails.

### Privacy and storage

Inspected inputs bypass chat search. Only **Teach** persists a label and numeric prototype in local storage. A prototype can reveal properties of private data, especially a simple pattern. The chat summary can include printable bytes. Site storage is unencrypted. Use a private profile and avoid secrets. Temporary chat skips stored labels and disables teaching. **Manage memory → Erase memory** clears labels in normal mode. The chat export excludes these labels. Keep the original examples separately if needed.

## Use the native engine

```sh
make sense
./build/pulse-sense --device
printf '01010101' > build/alternating.bits
printf '11111111' > build/ones.bits
printf '0101010101010101' > build/query.bits
./build/pulse-sense bits build/query.bits alternating build/alternating.bits ones build/ones.bits
make sense-test
make sense-arm
```

The terminal command takes a query file followed by label and example file pairs. It learns for this invocation. The host report checks OS, CPU and physical memory when exposed by the platform. Host totals may exceed process limits. The only files the classifier reads are the sample paths you select.

Use [pulse_sense.h](../include/pulse_sense.h) with [sense.c](../src/sense.c) on a board. Start with [the simulated sensor](../examples/sensor.c). Replace its read callback with an approved board driver, use a zero-initialized slot array and check every return value. The caller owns authentication, peripheral configuration, timing, storage and actuation. The library never writes registers, installs a driver, requests elevated privileges or runs data as code. Hardware whose input path cannot be trusted can provide false readings.

| Format | Native input |
| --- | --- |
| `rgb` | 192 bytes in row-major RGB order, 8 × 8 pixels |
| `sound` | 512–16,384 unsigned PCM samples at 8 kHz, silence near 128 |
| `text`, `code`, `bytes` | 1–16,384 raw bytes |
| `bits` | Text file of zeroes and ones in the CLI. In C, one unsigned 0 or 1 per byte |
| `series` | At least two unsigned 8-bit sensor samples |

A prototype is 67 bytes. A 1 KiB label budget fits 15 slots. `ps_capacity` caps the bank at 32. An encoded example needs 64 bytes. Input buffers, stack, firmware and driver memory are extra. On the tested Cortex-M4 cross-compile, Clang reported 184 bytes for the encoder stack frame. Recheck your own build, link runtime helpers and test on the target before relying on a driver. The browser allocates a separate 64 KiB Wasm page when the first example is encoded.
