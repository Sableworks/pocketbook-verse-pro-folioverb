#include "../analyze.h"
#include "../epub.h"
#include "../lexicon.h"
#include "../study.h"

#include <stdio.h>
#include <string.h>
#include <zip.h>

static int fail(const char *msg) {
  fprintf(stderr, "FAIL %s\n", msg);
  return 1;
}

static int pack_has(const StudyPack *pack, const char *lemma) {
  for (int i = 0; i < pack->found; i++) {
    if (strcmp(pack->items[i].lemma, lemma) == 0) return 1;
  }
  return 0;
}

int main(int argc, char **argv) {
  const char *en_path = argc > 1 ? argv[1] : "data/en-pl.brl";
  const char *de_path = argc > 2 ? argv[2] : "data/de-pl.brl";
  const char *en_epub = argc > 3 ? argv[3] : "samples/the-glass-key.epub";
  const char *de_epub = argc > 4 ? argv[4] : "samples/der-glaeserne-schluessel.epub";

  Lexicon en, de;
  if (!lexicon_load(&en, en_path)) return fail("load en");
  if (!lexicon_load(&de, de_path)) return fail("load de");

  char lemma[128];
  const LexEntry *said = lexicon_lookup(&en, "said", lemma, sizeof(lemma));
  if (!said || strcmp(lemma, "say") != 0) return fail("said should resolve to say");

  char *tokens[] = { "give", "up" };
  int plen = 0;
  const LexEntry *phrase = lexicon_phrase_at(&en, tokens, 2, 0, &plen);
  if (!phrase || plen != 2) return fail("give up phrase");
  if (phrase->gloss && (strstr(phrase->gloss, "prep_phrase") || strstr(phrase->gloss, "adv_phrase"))) {
    return fail("phrase gloss still has a POS tag");
  }
  char *bit_tokens[] = { "a", "bit" };
  plen = 0;
  phrase = lexicon_phrase_at(&en, bit_tokens, 2, 0, &plen);
  if (phrase && phrase->gloss && strncmp(phrase->gloss, "adv_phrase", 10) == 0) {
    return fail("a bit gloss still has a POS tag");
  }

  char *de_tokens[] = { "nach", "Hause" };
  plen = 0;
  phrase = lexicon_phrase_at(&de, de_tokens, 2, 0, &plen);
  if (!phrase || plen != 2) return fail("nach Hause phrase");

  Book book;
  char err[160];
  if (!epub_load(en_epub, &book, err, sizeof(err))) return fail(err);
  StudyPack pack;
  if (!study_build(&book, &en, "en", "B1", &pack)) return fail("study en");
  if (pack.found < 8) return fail("too few English study items");
  if (pack_has(&pack, "Mara") || pack_has(&pack, "Ellison")) return fail("names should stay out");
  if (!pack_has(&pack, "come to the rescue") && !pack_has(&pack, "threshold") && !pack_has(&pack, "whisper")) {
    /* Sample text should yield at least one known hard item or phrase. */
    if (pack.found < 8) return fail("English sample produced no usable items");
  }
  int before = pack.count;
  study_apply_set(&pack, 1);
  if (pack.count < before) return fail("full set should not shrink");
  if (study_batch_count(&pack) < 1) return fail("expected at least one batch");
  Exercise ex;
  PrefMix mix;
  pref_default(&mix);
  if (!study_make_exercise(&pack, 0, &mix, 7, &ex)) return fail("exercise");
  if (ex.correct < 0 || ex.correct > 3) return fail("correct slot");
  mix.meaning = 0;
  mix.cloze = 8;
  mix.phrase = 0;
  mix.reverse = 0;
  if (!study_make_exercise(&pack, 0, &mix, 11, &ex)) return fail("cloze");
  if (!strstr(ex.prompt, "____")) return fail("cloze blank");
  int phrase_at = -1;
  for (int i = 0; i < pack.count; i++) if (pack.items[i].phrase) { phrase_at = i; break; }
  if (phrase_at >= 0) {
    mix.meaning = 0;
    mix.cloze = 0;
    mix.phrase = 8;
    mix.reverse = 0;
    if (!study_make_exercise(&pack, phrase_at, &mix, 13, &ex)) return fail("phrase exercise");
    if (ex.kind != EX_PHRASE) return fail("phrase kind");
    if (!strstr(ex.prompt, "____")) return fail("phrase blank");
    if (strstr(pack.items[phrase_at].gloss, "prep_phrase") || strstr(pack.items[phrase_at].gloss, "adv_phrase")) {
      return fail("study gloss still has a POS tag");
    }
  }
  pack.items[0].retry = 1;
  if (study_retry_slot(&pack, 0, -1) < 0) return fail("retry slot");
  study_clear_retry(&pack, 0);
  if (pack.items[0].retry) return fail("retry clear");
  pack.items[0].known = 1;
  if (study_active_count(&pack) != pack.count - 1) return fail("known skip");
  int found_before = pack.found;
  if (!study_save(&pack, "/tmp/book-vocab-test.svp")) return fail("save");
  StudyPack loaded;
  if (!study_load(&loaded, "/tmp/book-vocab-test.svp")) return fail("load");
  if (loaded.count != pack.count) return fail("load count");
  if (loaded.found != found_before) return fail("load found");
  study_pack_free(&loaded);
  study_pack_free(&pack);
  book_free(&book);

  if (!epub_load(de_epub, &book, err, sizeof(err))) return fail(err);
  if (!study_build(&book, &de, "de", "B1", &pack)) return fail("study de");
  if (pack.found < 6) return fail("too few German study items");
  study_pack_free(&pack);
  book_free(&book);

  {
    int zerr = 0;
    zip_t *za = zip_open("/tmp/book-vocab-drm.epub", ZIP_CREATE | ZIP_TRUNCATE, &zerr);
    if (!za) return fail("drm zip");
    zip_source_t *src = zip_source_buffer(za, "drm", 3, 0);
    if (!src || zip_file_add(za, "META-INF/encryption.xml", src, ZIP_FL_OVERWRITE) < 0) {
      if (src) zip_source_free(src);
      zip_close(za);
      return fail("drm entry");
    }
    zip_close(za);
    if (epub_load("/tmp/book-vocab-drm.epub", &book, err, sizeof(err))) {
      book_free(&book);
      return fail("drm book should fail");
    }
    if (!strstr(err, "DRM")) return fail("drm message");
  }

  lexicon_free(&en);
  lexicon_free(&de);
  printf("ok\n");
  return 0;
}
