# Memory, decisions and speed in Pulse 2

## What the brain suggests

Speed involves several different processes. A nerve impulse travels along an axon. At many synapses a chemical signal changes how likely a receiving cell is to fire. Many populations work at the same time. Coordinated timing can support rapid computation in a circuit while a behavioral decision still requires integrating uncertain input. Treating the brain as a single processor with one clock obscures these differences. See [Cortical Specializations Underlying Fast Computations](https://pmc.ncbi.nlm.nih.gov/articles/PMC4924811/) and [Gold and Shadlen on decisions](https://pubmed.ncbi.nlm.nih.gov/17600525/).

Selective attention lets some information guide the next action. Working memory has a limited useful capacity, affected by grouping, task design and prior knowledge. A practiced skill can treat several elements as a familiar unit. Counting slots in software gives a predictable bound. It does not measure a person's capacity. See [Baddeley on working memory](https://www.nature.com/articles/nrn1201) and [Cowan on capacity](https://pmc.ncbi.nlm.nih.gov/articles/PMC2864034/).

Fast acquisition can conflict with preserving older associations. The [complementary learning systems account](https://pubmed.ncbi.nlm.nih.gov/7624455/) proposes different roles for rapid hippocampal learning and slower integration in neocortical networks. That motivates separating an individual observation from an inferred rule. A scheduled review of an old example has no new external evidence. Counting it as confirmation would let a system become more certain simply by repeating itself.

Neural activity also has an energy cost. [Attwell and Laughlin](https://pubmed.ncbi.nlm.nih.gov/11598490/) estimate components of that cost for rodent gray matter. Their numbers cannot be used as a power specification for a laptop. Pulse bounds graph expansion, loads small feature summaries and avoids continuous model computation while waiting for a command.

## Engineering choices

| Problem | Pulse 2 implementation | Testable failure |
| --- | --- | --- |
| Working context | A four-entry recent subject list and one pending question, held only in RAM. “It” refers to the most recent subject. | A change of subject can make a pronoun ambiguous. Use a name. |
| Rapid registration | A local observation gets an ID. Repeating the same relation increases its count. | Repeated evidence from one member cannot meet the two-member threshold. |
| Generalization | A live SQL view groups distinct class members by ability. It counts positive examples and exceptions separately. | A misleading sample can suggest an incorrect rule. Hypotheses require explicit confirmation. |
| Review | At startup and on `/review`, up to eight due records receive longer review intervals. `/ask` selects a missing observation, prioritizing classes with exceptions. | Review metadata is scheduling only. No simulated replay increases evidence. |
| Decisions | A breadth-first traversal favors direct evidence, then the nearest inherited facts. A conflicting class membership cannot propagate. Conflicting conclusions at equal depths cause abstention. | The 128-node and 12-level budgets can stop an inference. |
| Planning | A persistent dependency graph rejects cycles. Pulse returns the first unfinished prerequisite and explains its relation to the goal. | Pulse cannot infer omitted real-world dependencies or verify physical completion. |
| Perception | The [compact encoders and attention model](DESIGN.md) operate on chosen input. A taught label updates one prototype. | Similar features can come from different objects. Multimedia matching cannot identify arbitrary scenes or transcribe speech. |

The implementation uses symbolic search, pooled attention, online prototypes and a small conversation engine. It does not model individual neurons, reproduce subjective experience, or demonstrate human-level general intelligence. Only explicit terminal operations alter the terminal store. A user-supplied goal, document or web excerpt never becomes a shell instruction.

## Measure the right thing

Run `pulse --bench` to repeat one native chat rule 20,000 times. The program checks the word “fly” in each response. This is a narrow CPU microbenchmark of the existing in-memory chat rule. It excludes SQLite, the new graph, file reading, process startup and printing. Use `python3 tools/benchmark_terminal.py` for fresh-process wall times on the new graph and planner with a disposable database. Neither is a comparison to human response times.

The [terminal tests](../tests/terminal.py) exercise persistence across processes, evidence paths, pronouns, class exceptions, conflicting statements, active questions, privacy, planning and sample matching. For broader evaluations, hold out new classes, ambiguous sentences, multi-speaker corrections and distractors. Measure accuracy, abstention, false positives, p50 and p95 latency, memory and energy separately.
