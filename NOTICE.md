# Source and data notices

The MIT license applies to original Pulse software. Third-party content has separate terms.

- [Stanford SQuAD 2.0](https://rajpurkar.github.io/SQuAD-explorer/) by Pranav Rajpurkar, Robin Jia, Percy Liang and collaborators includes text from Wikipedia contributors. The training examples and optional passage index use [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The [Reader](docs/READER.md) learns numerical weights from sentence features and labels. Pulse distributes these reader weights under the same CC BY-SA 4.0 terms. The source dataset and local index are excluded from Git.
- [Quranic Arabic Corpus](https://corpus.quran.com/download/) by Kais Dukes and collaborators supplies annotated data, Pickthall translation files and chapter metadata. See the pinned [upstream source](https://github.com/kaisdukes/quranic-corpus-api/tree/17a9062416eccc332111ef3e84f74072d709e187/src/main/resources/data), [GPL text](data/quran/GPL-2.0.txt) and [verbatim notices](data/quran/NOTICES.txt).
- [Tanzil](https://tanzil.net/docs/Text_License) supplies the verified Uthmani Arabic text. Preserve the original words and notices, indicate the source and include a link to [Tanzil](http://tanzil.info). Review the supplied edition’s attribution and no-change conditions.
- [Arabic-script morphology](https://github.com/mustafa0x/quran-morphology/tree/8f38b39016824284f9ed16ae15069ff9102c4acf) comes from mustafa0x’s fork. Its [upstream notes](data/quran/SEGMENTS.md) describe differences from the corpus.
- The [training report](models/training.json) describes the byte-weight predictor trained on those inputs. [Study and training notes](docs/QURAN.md) detail the procedure. The study notes in data/answers.tsv are project-authored paraphrases with verse references.
- The digit demo was trained using the scikit-learn distribution of the [UCI handwritten digits dataset](https://archive.ics.uci.edu/dataset/80/optical+recognition+of+handwritten+digits) by E. Alpaydin and C. Kaynak. The original training dataset is excluded.
- Retrieved excerpts remain attributable to the linked publishers. [Wikipedia](https://en.wikipedia.org/wiki/Wikipedia:Copyrights) text is contributed by its editors. Follow a source link to consult the page history and current license. Search archives are personal runtime data and excluded from the release.

Use the original source terms when distributing study editions. The repository publishes a hash-pinned fetcher and provenance files. Each user downloads the reference inputs separately.
