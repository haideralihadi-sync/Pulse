# Pulse V4 continuation experiment

This local build continues the [tagged V4.0.0 model](https://github.com/haideralihadi-sync/Pulse/tree/v4.0.0). It runs in the same offline terminal. Use `/lm` to check for 43,665,408 parameters and value residuals. The model remains experimental.

## Results on this Mac

All scored replies came from the unchanged native sampler with a fresh temporary profile per case. The first turn of each follow-up exercise remains in its temporary session. The two scored sets below were fixed before continuation. The stress check was written after training and was excluded from model selection.

| Direct generation | V4.0.0 | Continuation | Learned value connections disabled |
| --- | ---: | ---: | ---: |
| Original checks | 6/12 | 9/12 | 9/12 |
| Additional checks | 7/64 | 48/64 | 48/64 |
| Larger numbers, longer chains and paraphrases | 0/24 | 6/24 | Unmeasured |
| Held-out reply loss, nats per target | 2.595135 | 2.567833 | 2.567799 |
| Held-out overall loss, nats per target | 3.008679 | 3.066680 | 3.066656 |

The model improved at reading short passages, ordering names and arithmetic within the training range. It now gives 44 and 15 for the two original sums. One copy answer regressed from “Jules amber plate” to “Jules violet plate”. Both original general-knowledge questions still failed. The [open replies](../models/Pulse4-eval.json) include a useful introduction, an incorrect explanation of lightning and a study request repeated back verbatim.

| Additional checks | V4.0.0 | Continuation |
| --- | ---: | ---: |
| Add two numbers | 0/8 | 7/8 |
| Subtract two numbers | 0/8 | 5/8 |
| Copy text | 3/8 | 8/8 |
| Connect a person to an object | 1/8 | 7/8 |
| Notice missing information | 1/8 | 8/8 |
| Order people by height | 0/8 | 6/8 |
| Recall a name on the next turn | 2/8 | 7/8 |
| Basic facts | 0/8 | 0/8 |

**Limits.** The stress set scored 0/8 on three-digit arithmetic, 2/8 on longer comparison chains and 4/8 on paraphrased purchase questions. In the additional checks both negative subtraction examples failed. The new subtraction exercises always use nonnegative results. Several rare names were changed or completed as ordinary words. Use the calculator and check sources for factual claims. No evidence here establishes general reasoning, frontier chat quality, AGI or autonomous recursive self-improvement.

**Tool-assisted results.** The [installed terminal](../models/experiments/v4/tools.json) passed all 16 stress cases supported by the calculator and comparison solver with `/solve`. This includes all eight larger calculations and eight longer chains. The check also required `/why` to identify the calculator or return three supporting statements. It excludes the eight paraphrase questions. Neural generation alone passed two of those same 16 cases.

**Selection.** The 8,000-step export had the best combined GPU objective. Its overall validation loss increased from 2.921 to 3.122 on the original 96 windows. Local selection retained 75% of the update from the base to that export. On the smaller selection windows the resulting general loss rose from 2.755 to 2.825, within the preset 3% limit. The held-out overall loss rose about 1.9% while held-out reply loss improved about 1.1%. The new connections had no impact on any of the 76 scored response strings when disabled after training. Their effect on test loss was negligible. The results support the combined tuning recipe for these narrow tasks. There is no demonstrated independent benefit from the additional connections.

Inspect the [GPU history](../models/experiments/v4/history.json), [training and selection record](../models/Pulse4.json), [input audit](../models/experiments/v4/audit-inputs.json), [test loss and ablation](../models/experiments/v4/audit.json), [additional baseline](../models/experiments/v4/transfer-base.json), [additional outputs](../models/experiments/v4/transfer-final.json), [stress baseline](../models/experiments/v4/stress-base.json) and [stress outputs](../models/experiments/v4/stress-final.json). The disabled-path runs have separate [original](../models/experiments/v4/direct-ablated.json) and [additional](../models/experiments/v4/transfer-ablated.json) results.

## Why the original model missed six questions

I reproduced the [original outputs](../models/experiments/v4/base.json) in fresh temporary sessions. All three short copy tasks passed. The two short passage questions split one each. The model answered the missing-information prompt correctly, got one ordering question right and missed both sums and both factual questions.

- **Arithmetic** — The original generated lessons sampled first operands from 0 through 14 and second operands from 0 through 11. Neither tested pair was in that range. The generator predicted plausible strings such as `19` for `19 + 25`. The native calculator handled that sum correctly.
- **Evidence** — The model invented a blue box when the text said red key, and named Emma in a comparison that never mentioned Emma. The [old curriculum](../tools/v4/corpus.py) always presented height relations from tallest to shortest. That allowed a first-name shortcut. It does not establish that the model used that shortcut.
- **Factual recall and instructions** — The model repeated Japan as its own capital and echoed an instruction instead of giving a number. These errors combine recall and format failures. Two examples cannot distinguish what the model knows from what the sampler emits.
- **Training coverage** — The recovered checkpoint had 62,521,344 token positions for 43,659,776 parameters, about 1.43 positions per parameter including repeats. The planned GPU reply-only phase had not started. The later CPU run covered 88,132 supervised targets and updated the last three blocks and final normalization. The ratio describes a small training budget. It does not determine a required token count. [Hoffmann et al.](https://arxiv.org/abs/2203.15556) studied larger models and budgets.
- **Evaluation** — The fixed sampler, 512-token context, model capacity, pretraining mix and decoding errors all remain potential constraints. There is no controlled attribution of each error to a single cause. The extra 64 checks include unseen combinations, reversed edges, follow-ups and related templates. They are an internal diagnostic.

## What changed

**Architecture.** Each attention block after the first can add a learned, channel-wise multiple of the first block's value vector at the same token. The 11 × 512 coefficients start at zero, so adding the path initially preserves the model. The extra 5,632 parameters occupy 22,528 bytes as float32. The native decoder reuses the existing first-layer cache. This is an adaptation of [value residual learning](https://arxiv.org/abs/2410.17897). A zeroed-path comparison measures sensitivity after joint training. Isolating its training benefit would require an equally trained control model.

**Data.** The continuation has 174,104 training examples, including 44,279 public examples from the pinned [SmolTalk](https://huggingface.co/datasets/HuggingFaceTB/smoltalk) everyday, OpenHermes, constraints and math shards. The rest are generated tasks and terminal lessons. These include varied name lengths, reversed and shuffled comparisons, missing information, arithmetic with operands below 100, short dialogue, location changes, object transfers and constrained writing. The build reserves test operand pairs and filters normalized first prompts. A separate check found no exact token matches for the 80 evaluation openers across 180,016 training user turns. Templates and some vocabulary overlap by design. Prior pretraining may have seen similar text. No personal profile was used.

**Training.** A single NVIDIA L4 continued from the released int8 weights using mixed precision and AdamW. It completed 8,000 steps over 328,354 example presentations, 14,739,270 non-padding token positions after the start marker and 6,924,463 supervised reply targets including end markers. These totals include repeats. Each row contains one example, with user, role and padding labels masked. The shared table, every decoder block, normalization and new coefficients were trainable. The original tokenizer and 512-token limit were retained.

**Bounded feedback.** The trainer adjusts exercise sampling from validation loss while retaining public conversation batches. It checks candidates again after quantization and exports the best combined development objective. A local [weight interpolation](https://arxiv.org/abs/2109.01903) check then compares five mixes using 32 validation windows per original stream, 32 public examples and 64 per generated skill. It rejects any mix that raises either original validation loss by more than 3% on those windows. The rule applies to validation only. The final audit uses 128 distinct later windows from each original stream. Development losses from different subsets should not be compared directly.

**Personalization.** During offline chat, only the personal output branches train. The existing learner can activate or remove branches. A new comparison scores incoming user tokens against the frozen base before each update. After at least four eligible turns and 64 tokens, the learner pauses its influence if it costs more than 0.03 nats per token. It can resume after improving by more than the same margin on a later window. Explicit corrections remain available. This measures next-token prediction of user wording. It cannot establish factual accuracy, redesign the whole model or autonomously retrain the shared decoder. Profiles remain unencrypted. Personal weights and trial counters are keyed by the model digest, so the new build starts a separate head. Other saved memory can still be shared. Use `--temporary` for isolation.

**Tools.** Ordinary chat and `/solve` now recognize some inline comparisons and simple single-predicate paragraphs. Try `Zara is older than Ana. Mina is younger than Ana. Who is oldest?` followed by `/why`. The terminal also passes simple two-number requests such as “Subtract 92 from 187” to its calculator. In this checkout, ordinary chat can ask for clarification on unsupported questions. Use `/generate` for free generation. The direct tests call `/generate` in temporary profiles and require the unverified generation label. Tool outputs never earn points in those tests.

## Reproduction

Build and evaluate the current checkout with the commands below. The evaluations use the native binary. The first also produces four unscored replies and a local adaptation check.

```sh
make terminal-check
python3 -B tools/v4/evaluate.py build/pulse-terminal --output build/direct.json
python3 -B tools/v4/transfer_eval.py build/pulse-terminal build/transfer.json
python3 -B tools/v4/transfer_eval.py build/pulse-terminal build/stress.json --stress
python3 -B tools/v4/tool_eval.py build/pulse-terminal build/tools.json
```

To reproduce training, use a clean workspace with the V4.0.0 tag available. Extract the original resources and prepare the [V4 public seed](PULSE-4.md#rebuild-and-evaluate) and cached Parquet shards. Keep the original tokenizer and seed hashes. The scripts require the V4 Python dependencies plus PyTorch for local selection. Run `python3 -B tests/value_residuals.py` in that environment to check causality, gradients, checkpoint round trips and the selection rule. Colab requires a separate authorized account and compute allowance. No cloud service is needed for chat.

```sh
mkdir -p build/reason/release
git archive v4.0.0 models/Pulse4.bin models/Pulse4.bpe models/Pulse4.json | tar -x -C build/reason/release --strip-components=1
python3 -B tools/v4/curriculum.py
python3 -B tools/v4/check_curriculum.py
```

Review the sources, agreements and curriculum digest before starting a billable job. The following invocation requests a new runtime, downloads checked snapshots and asks Colab to discard the runtime's temporary files on completion or failure. Use a separate output directory or archive the entire previous run first. The launcher refuses to reuse an existing runtime record. Keep the monitor connected and check runtime status if interrupted. The eight thousand step cap, training timer and transfer reserve can yield a different final step on other hardware.

```sh
python3 -B tools/v4/continue_colab.py start --project YOUR_PROJECT \
  --curriculum-sha256 REVIEWED_SHA256 --use-allowance --release-on-completion-or-failure
python3 -B tools/v4/balance.py build/reason/snapshot-8000 build/reason/selected
python3 -B tools/v4/audit.py build/reason/selected
python3 -B tools/v4/stage.py build/reason/selected build/reason/candidate
make -C build/reason/candidate terminal
```

Replace the example snapshot number with the verified selection in `build/reason/history.json`. Stage again with `--ablate` and a different destination to remove the value residuals. Run each native evaluation from its own staged directory. The ablation binary is for sensitivity checks only. Training uses one seed and is hardware-dependent.
