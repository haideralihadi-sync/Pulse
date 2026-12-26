# Pulse 3.1.0 · Offline generation and adaptive models

Enter `pulse` and try the following turns in one session.

```text
/model
My name is Ada.
I am building a solar garden.
Suggest a first experiment for my project in two sentences.
A robin is a bird. A bird can fly. Pip is a robin.
Explain why Pip can fly.
/why
/shorter
/solve What is 15% of 240?
/learning
```

The program can draw on earlier statements and score possible responses. A model can still omit a requested detail or generate a wrong answer. For verifiable arithmetic, use the built-in calculator. Use `/read` for direct quotations and `/think` for proofs over the supported comparison vocabulary.

## Three separate learning mechanisms

| Component | What changes | When |
| --- | --- | --- |
| Personal language model | Word transitions, context length, facts, exact corrections and style preferences | During ordinary conversations |
| Pulse Reader | Candidate hidden units, activation functions, connections, extra layers, word scores and cutoff | During a local `make evolve` training run |
| Pulse GRU | Output weights and extra hidden blocks | After eligible messages and explicit corrections |

The reader search is a bounded form of recursive architecture optimization. Its candidates use the previous winner as a parent, so later blocks can learn from earlier hidden states. The search algorithm and its evaluation criteria stay fixed. Pulse does not rewrite its source, start unattended jobs, execute its own outputs or establish open-ended intelligence.

## Native generation in 3.1

The [Pulse language model guide](PULSE-LM.md) covers the new native decoder, its training sources, measurements and limits. The previous server integration has been removed. The calculations, evidence reader and planning features work independently. Use `/solve` to try a supported calculation or local evidence. Use `/generate` to sample experimental text.

## What a conversation teaches

Each eligible ordinary user message updates a variable-order predictor inside SQLite. Before learning the next word, Pulse scores predictions using one, two and three words of context. An absent longer context falls back to a shorter one. A discounted score favors recent performance, with a small penalty for complexity and a margin before switching orders. The active context length can grow or shrink after 12 predictions. The predictor stores up to 2,048 transitions. It processes at most 128 ASCII words per message, each limited to 23 letters.

For a reproducible demonstration in a fresh `pulse --temporary --core` session, repeat the first two lines below five times and then use the commands.

```text
Blue sky opens.
Red sky closes.
/learning
/predict blue sky
/predict red sky
```

With this sequence, the two-word model wins and distinguishes “opens” from “closes”. `/predict` exposes the learned continuation. Generated prose is never treated as a training example. The predictor is separate from fact recall and the neural decoder. A statistical association is not evidence for a factual claim.

* Use `/correct ANSWER` immediately after a question to teach an exact reply, up to 512 bytes. The correction takes priority on a repeated question, ignoring ASCII case. Show these pairs with `/corrections` and remove a pair with `/forget-correction ID`.
* Use `/memory` and `/facts` to examine profile entries and graph observations. Remove those with `/forget-chat ID` or `/forget ID`. Because word patterns combine many messages, a successful fact or profile deletion also resets personal neural weights and all personal word patterns to avoid retaining fragments. You can clear the predictor separately with `/forget-patterns`. Deleting a correction resets the personal GRU as well.
* Standard sessions retain the existing `~/.pulse-v2/memory.db` so earlier installations keep their data. Word fragments, personal facts and correction pairs may be sensitive. A context fingerprint does not anonymize a sequence. Memory is unencrypted. Pulse skips recognized secrets and requests beginning with “don't remember” or “do not remember”. This filter cannot recognize every secret. Shell arguments can be stored by your shell.

## Architecture experiment

The reader starts with the released [2.5 checkpoint](READER.md). The search adds up to four residual blocks over the verifier. Each trial chooses a subset of inputs by correlation with the current model's errors on the fitting set. Eligible inputs include the original 72 verifier values, 16 phrase and coverage features, three optional vocabulary statistics and earlier hidden outputs. The lexical table requires at least 60 observations across at least 20 fitting articles to reduce dependence on individual topics.

Each round explores ten configurations with 4, 8 or 12 hidden units, 8, 16 or 32 incoming features, and ReLU or tanh activations. New output weights start at zero to preserve the parent prediction. Adam fits only the new block, then the residual update is halved. The cutoff targets the previous number of returns on 3,623 calibration questions. The selection set contains 3,450 other questions. A candidate must pass the [existing quality criteria](ARCHITECTURE-2.5.md), preserve combined selection accuracy and beat both the starting and current models. A small size penalty breaks near ties. If no candidate qualifies, the search stops.

In the published run, the first winner had 32 inputs and four ReLU units. The second used 16 inputs and eight tanh units, including connections to three earlier hidden units. The next ten proposals failed. Selection accuracy rose from 62.06% to 62.52%. A separate continuation with a new seed also stopped without finding a better child. [Architecture.json](../models/Architecture.json) records the public training result. Numeric validation checks the base model digest, weights, vocabulary, permissible shapes and acyclic connections before generating C constants.

| Official SQuAD 2.0 development measurement | Default reader | Evolved reader |
| --- | ---: | ---: |
| Questions given their original passage | 11,873 | 11,873 |
| Supported returns | 3,792 | 3,731 |
| Correctly declined unanswerable questions | 3,805 | 3,857 |
| Total correct decisions | 7,597 | 7,588 |
| Combined accuracy | **63.99%** | 63.91% |

The extra 52 correct refusals came at the cost of 61 supported returns. The default stays at the stronger published baseline. Switch with `/reader evolved` or `pulse --evolved` and revert with `/reader base`. The extra parameters and indices account for 4,252 bytes before metadata and alignment. This comparison covers sentence selection, not the quality of generated chat. Development results informed the design. Independent evaluation on fresh data is still needed.

### Run the search offline

A C compiler, Python with NumPy and both checksum-matched [SQuAD 2.0](https://rajpurkar.github.io/SQuAD-explorer/) files under `build/training/` are required. They are already cached on the development machine. For a new checkout, follow the [training setup](READER.md) once while online. The search itself fails closed when inputs are missing. It never reads conversation databases or invokes Colab.

```sh
make evolve PYTHON=build/train-env/bin/python
build/evolved/pulse --evolved --temporary
```

This continues from the shipped experimental architecture with a different mutation seed. The command scores the compiled candidate and builds a separate binary. It leaves the installed program and reference models untouched. For a fresh search from the original reader, run the following.

```sh
build/train-env/bin/python -B tools/evolve.py --fresh --output build/reproduction
python3 -B tools/evaluate_reader.py --offline --model build/reproduction
```

Vary `--seed` to explore other initializations. Numerical differences across machines are possible. The full search can consume hundreds of MB on the training machine. Terminal inference never requires this environment.

The design draws on [function-preserving network growth](https://arxiv.org/abs/1511.05641) and [evolutionary architecture search](https://arxiv.org/abs/1802.01548). Pulse implements its own residual search. The [source](../tools/evolve.py) and [tests](../tests/evolution.py) specify its limits.
