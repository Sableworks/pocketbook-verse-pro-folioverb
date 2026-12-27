# Attribution

**Packaging:** Sableworks · created by Mateusz Blumensztajn

## Dictionary content

Polish glosses come from the Sableworks English–Polish and German–Polish dictionaries, via the compact Beside Reader data files.

Those dictionaries use lexical content from:

- [Wiktionary](https://www.wiktionary.org/) via [Kaikki.org](https://kaikki.org/) / wiktextract
- [Polish Wiktionary](https://pl.wiktionary.org/) via Kaikki
- [FreeDict](https://freedict.org/) and WikDict

That lexical content is **Creative Commons Attribution–ShareAlike (CC BY-SA)**. Keep upstream attribution when redistributing the gloss files or substantial extracts.

Full CC BY-SA 4.0 text: https://creativecommons.org/licenses/by-sa/4.0/

## Word frequency

Level cutoffs use frequency estimates from [wordfreq](https://github.com/rspeer/wordfreq). The wordfreq code is Apache-2.0. The included frequency data are CC BY-SA 4.0.

## English CEFR tags

`data/en-cefr.tsv` is a compact English headword-to-level map used only to keep the chosen study level meaningful.

- A1–B2 tags come from *The CEFR-J Wordlist Version 1.5*. Compiled by Yukio Tono, Tokyo University of Foreign Studies. Retrieved from the Open Language Profiles mirror of the CEFR-J list. Copyright Tono Laboratory, TUFS. The list may be used for research and commercial purposes with citation.
- C1–C2 tags come from the *Octanove Vocabulary Profile C1/C2* version 1.0 by Octanove Labs, published with Open Language Profiles, licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).

The map keeps the lowest listed level for a headword, splits slash variants, and drops entries that are not plain lemmas or short phrases.

## German CEFR tags

`data/de-cefr.tsv` is a compact German lemma-to-level map built from the [wordhoard](https://github.com/natema/wordhoard) 0.1.0 dataset, licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).

Upstream attribution required by that dataset:

- Wiktionary contributors, for German via [gambolputty/german-nouns](https://github.com/gambolputty/german-nouns)
- OpenSubtitles frequency lists via [hermitdave/FrequencyWords](https://github.com/hermitdave/FrequencyWords)
- spaCy lemmatisation and POS models

The wordhoard notes say Goethe-Institut A1–B1 lists were used only to calibrate the German frequency-to-level mapping. Those lists are not included here. The bundled file keeps one lowercase lemma and the lowest estimated level, and drops the original part-of-speech and inflection columns. German levels are estimates, not an official exam list. Untagged German items still fall back to a frequency window.

## Sample books

`The Glass Key` and `Der gläserne Schlüssel` are original sample texts written for Beside Reader and reused here.
