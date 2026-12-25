# Learning across input formats

Pulse 1.5 separates input decoding, a small learned format detector, feature extraction, decisions and user feedback. This is a focused review of relevant published designs. The project has no evidence for general intelligence or comparative superiority over private models.

## Research and implementation

| Research | Decision for Pulse |
| --- | --- |
| [Attention Is All You Need](https://arxiv.org/abs/1706.03762), [Set Transformer](https://arxiv.org/abs/1810.00825) and [Perceiver](https://arxiv.org/abs/2103.03206) | Compress token evidence using three learned attention pools. Each query is fixed after training. Computing one score per token per head keeps memory linear. This omits deep self-attention, position-dependent reasoning and a generative decoder. |
| [ByT5](https://arxiv.org/abs/2105.13626) | Retain a byte path even for unknown scripts and file types. Byte counts and adjacent pairs preserve some local structure but discard most ordering and cannot translate text. |
| [Vision Transformer](https://arxiv.org/abs/2010.11929) and [CLIP](https://arxiv.org/abs/2103.00020) | Preserve spatial arrangement in a grid. Small RGB blocks and edge differences are inexpensive. A label links examples across formats only when explicitly taught in both. No pretrained visual semantics are included. |
| [Audio Spectrogram Transformer](https://arxiv.org/abs/2104.01778) and [Whisper](https://arxiv.org/abs/2212.04356) | Time structure matters. Four windows with amplitude and lag features support comparing short recordings. Speech recognition requires a separate trained decoder and language data. |
| [Prototypical Networks](https://arxiv.org/abs/1703.05175) | Keep a center per label per modality. Here encoders use fixed features. A new example updates that center, with weight capped at 15 for past samples. Ties or high distances lead to abstention. |
| [MobileNets](https://arxiv.org/abs/1704.04861), [MCUNet](https://arxiv.org/abs/2007.10319) and [integer quantization](https://arxiv.org/abs/1712.05877) | Use caller-owned buffers, explicit capacities and byte-sized feature vectors. Format weights use signed bytes on disk. The attention computation uses floating point. |
| [Retrieval-augmented generation](https://arxiv.org/abs/2005.11401) | Keep growing evidence outside the model and retain source links. Pulse retrieves excerpts and builds explicit answers. It has no pretrained text generator for summarization. |

## Format model

The [trainer](../tools/train_route.cjs) builds a fixed inventory of 94 token IDs including generic classes. For each head a table holds one attention logit and six values per ID. A softmax over the token positions assigns weights. The weighted class values from each head are summed before the final softmax. The trainer differentiates both logits and values, uses Adam for 240 updates and rounds the result to signed bytes at a scale of 1/32. Size is 94 × 3 × 7 = 1,974 bytes. Token order is lost within a head. Ambiguous code, natural language with programming terms and unsupported languages can be misclassified.

The [report](../models/Route.json) covers six classes. 54 original snippets and 60 deterministic combinations trained the model. Its top class matched 24 of 24 short held-out snippets. On 24 separate repository files the initial classifier returned 18 correct and 6 uncertain. Adding longer training examples improved this to 21 correct and 3 uncertain at the 0.70 cutoff on the v1.5 tree. These files informed development. They are a diagnostic set, not an independent performance benchmark. The scores have no probability calibration. Neither test measures conceptual understanding or code correctness.

```sh
node tools/train_route.cjs --check
node tools/evaluate_route.cjs
make sense-test
```

The first command repeats training and compares weights and metrics with the committed files. The second evaluates the current checkout. Changing file contents can change the result. For future studies hold out entire repositories, group recordings by source and images by scene, publish false accept rates and report peak device memory. See [the format and sensor guide](INSPECT.md) for constraints.
