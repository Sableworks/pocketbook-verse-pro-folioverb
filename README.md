# Folioverb

Folioverb is a local PocketBook study app for Polish speakers learning English or German. It builds vocabulary practice from a DRM-free EPUB. The on-device subtitle is **Słownictwo z książki**.

Created by **Mateusz Blumensztajn** / **Sableworks**.

The app is offline. It does not call a network service and does not use AI on the reader. Reading stays in Beside Reader or the stock reader.

## What it does

- Start by choosing English or German, then B1, B2, C1, or C2. Nothing is preselected.
- A short learner survey and three small tasks suggest a learning profile. The result is a suggestion, not a diagnosis. The profile screen keeps that disclaimer, the suggested intelligence type, how such learners usually study, and practical tips.
- Open a DRM-free EPUB, or the sample story for the chosen language. The last opened book can be reopened from the home screen.
- The book is analysed once. English and German items use CEFR tags when a lemma is listed: the chosen level and the next one up. A higher level also keeps a lower frequency ceiling, so a still-common word stays out even if a list tags it. Untagged items use a frequency window for the chosen level. A phrase stays out when every part is below the chosen level. Plural and grammar-only stubs are resolved to the base lemma or dropped. The card keeps the dictionary sense that matches the word's use in the sentence, and a capitalised German noun is not replaced by a look-alike verb. Untagged phrases at C1 and C2 must also be uncommon. Phrases otherwise go through the same level filter as single words.
- After analysis you choose a short set of about 40 items or the full set.
- You may mark known words, or skip that review. A card can still be marked as known later.
- Each batch of about 10 items starts with an introduction round. After that, exercises come in mixed order and do not show the translation immediately before the question.
- Exercise types include meaning, reverse, cloze, context, matching, phrase order, a position grid, a tap sequence, and a syllable-count check. Long book sentences are shortened around the target word so the blank stays on screen. The rhythm check asks for a word with a given syllable count and does not repeat the card word as the answer. Some types fit more than one learning profile. After the batch, missed items can be repeated from the summary screen.
- Library and batch lists can be paged on screen. Hardware page keys still work.
- Progress stays on the reader.

## Screenshots

- [`photos/01-splash.png`](photos/01-splash.png) — Sableworks splash
- [`photos/01-splash-name.png`](photos/01-splash-name.png) — Folioverb splash
- [`photos/02-start.png`](photos/02-start.png) — language and level
- [`photos/04-pref.png`](photos/04-pref.png) — learner survey
- [`photos/05-home.png`](photos/05-home.png) — home
- [`photos/06-library.png`](photos/06-library.png) — library
- [`photos/10-card.png`](photos/10-card.png) — pack introduction card
- [`photos/11-quiz.png`](photos/11-quiz.png) — later tap exercise

## PocketBook

The device app is a native InkView program for the **PocketBook Verse Pro Color (B300)**. The on-device UI is in Polish. Other PocketBook models are untested.

Copy `folioverb.app` to `applications/` and the `folioverb` folder with `en-pl.brl`, `de-pl.brl`, `en-cefr.tsv`, and `de-cefr.tsv` to `/mnt/ext1/folioverb/`. Disconnect USB before launching the app.

Progress is stored in `/mnt/ext1/system/folioverb.ini`. Analysed books are cached in `/mnt/ext1/system/folioverb/`.

## Build from source

Packed dictionaries are already in `data/`. Rebuilding them needs the Beside Reader JSON gloss files next to this tree, or at `../beside-reader/data`.

```bash
python3 scripts/build_data.py
python3 scripts/embed_samples.py
docker run --rm --platform linux/amd64 -v "$(pwd):/project" -w /project pb-rsvp-builder \
  -c 'mkdir -p build && cd build && cmake -DCMAKE_TOOLCHAIN_FILE=/SDK/share/cmake/arm_conf.cmake .. && cmake --build .'
```

Host smoke test:

```bash
docker run --rm --platform linux/amd64 -v "$(pwd):/project" -w /project pb-rsvp-builder \
  -c 'apt-get update -qq && apt-get install -y -qq libzip-dev libxml2-dev >/dev/null && cc -O2 -Wall -I. -I/usr/include/libxml2 -o /tmp/folioverb_host tests/host_smoke.c epub.c lexicon.c gloss.c analyze.c study.c profile.c -lzip -lxml2 -lz -lpthread && /tmp/folioverb_host'
```

## Licence

The trainer code is MIT. See [`LICENSE`](LICENSE).

Dictionary glosses remain **CC BY-SA**. See [`ATTRIBUTION.md`](ATTRIBUTION.md).
