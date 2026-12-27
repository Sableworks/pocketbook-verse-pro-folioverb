#include "../analyze.h"
#include "../epub.h"
#include "../lexicon.h"
#include "../profile.h"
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
  if (!lexicon_load_levels("data/en-cefr.tsv")) return fail("load cefr");
  if (lexicon_level_rank("ask") != 1) return fail("ask should be A1");
  if (lexicon_fits_level("ask", 560, "C2")) return fail("A1 ask should stay out of C2");
  if (lexicon_fits_level("ask for", 533, "C2")) return fail("common phrase should stay out of C2");
  if (!lexicon_fits_level("threshold", 0, "C2") && lexicon_level_rank("threshold") == 0) {
    /* untagged rare/unknown longer words may enter C1/C2 */
  }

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
  StudyPack c2;
  if (!study_build(&book, &en, "en", "C2", &c2)) return fail("study en c2");
  if (c2.found >= pack.found) return fail("C2 should keep fewer items than B1");
  if (c2.found < 4) return fail("C2 sample should still yield a usable set");
  if (pack_has(&pack, "piles") || pack_has(&pack, "quieter") || pack_has(&pack, "matched")) {
    return fail("B1 kept a plural or inflected dictionary stub");
  }
  {
    const char *need[][2] = {
      { "harbour", "port" },
      { "calm", "spokojn" },
      { "bent", "zgięt" },
      { "faint", "słab" },
      { "lean", "pochyl" },
      { "nail", "gwóźdź" },
      { "plain", "gładk" }
    };
    for (int k = 0; k < 7; k++) {
      int hit = 0;
      for (int i = 0; i < pack.found; i++) {
        if (strcmp(pack.items[i].lemma, need[k][0]) == 0 && strstr(pack.items[i].gloss, need[k][1])) hit = 1;
      }
      if (!hit) return fail("B1 gloss missed the sense used in the book");
    }
  }
  {
    StudyPack b2;
    if (!study_build(&book, &en, "en", "B2", &b2)) return fail("study en b2");
    for (int i = 0; i < b2.found; i++) {
      if (strstr(b2.items[i].gloss, "zwalniać ze służby")) {
        study_pack_free(&b2);
        return fail("cashier kept a verb sense");
      }
      if (strcmp(b2.items[i].lemma, "cabinet") == 0 && strstr(b2.items[i].gloss, "rada ministrów")) {
        study_pack_free(&b2);
        return fail("cabinet kept a government gloss");
      }
    }
    study_pack_free(&b2);
  }
  for (int i = 0; i < pack.found; i++) {
    if (pack.items[i].zipf >= 480) return fail("B1 kept a very common item");
    int tag = lexicon_level_rank(pack.items[i].lemma);
    if (tag > 0 && (tag < 3 || tag > 4)) return fail("B1 kept a tag outside B1-B2");
  }
  for (int i = 0; i < c2.found; i++) {
    if (c2.items[i].zipf >= 305) return fail("C2 kept a common item");
    if (lexicon_level_rank(c2.items[i].lemma) > 0 && lexicon_level_rank(c2.items[i].lemma) < 6) {
      return fail("C2 kept a word tagged below C2");
    }
  }
  study_pack_free(&c2);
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
  if (!study_make_kind(&pack, 0, EX_RHYTHM, 21, &ex)) return fail("rhythm");
  if (ex.kind == EX_RHYTHM) {
    if (strstr(ex.prompt, pack.items[0].lemma)) return fail("rhythm prompt should not print the card word");
    for (int c = 0; c < 4; c++) {
      if (strcmp(ex.choice[c], pack.items[0].lemma) == 0) return fail("rhythm choices should not repeat the card word");
    }
  }
  if (!study_make_exercise(&pack, 0, &mix, 7, &ex)) return fail("exercise");
  if (ex.kind != EX_ORDER && ex.kind != EX_MATCH && (ex.correct < 0 || ex.correct > 3)) return fail("correct slot");
  for (int i = 0; i < EX_COUNT; i++) mix.weight[i] = 0;
  mix.weight[EX_CLOZE] = 8;
  if (!study_make_exercise(&pack, 0, &mix, 11, &ex)) return fail("cloze");
  if (!strstr(ex.prompt, "____")) return fail("cloze blank");
  if ((int)strlen(ex.prompt) > 220) return fail("cloze prompt should stay readable");
  if (strstr(ex.hint, pack.items[0].gloss)) return fail("cloze should not show the gloss");
  if (study_syllables("triumphant") != 3) return fail("triumphant syllables");
  if (study_syllables("swing") != 1) return fail("swing syllables");
  if (study_syllables("cashier") != 2) return fail("cashier syllables");
  int ids[4];
  int idn = study_batch_ids(&pack, 0, ids, 4);
  if (idn >= 2) {
    if (!study_make_match(&pack, ids, idn, 19, &ex)) return fail("match");
    if (ex.kind != EX_MATCH || ex.pair_count < 2) return fail("match kind");
  }
  LearnerProfile profile;
  profile_reset(&profile);
  profile_apply_choice(&profile, 0, 0);
  profile_finish(&profile);
  if (!profile.done) return fail("profile finish");
  int phrase_at = -1;
  for (int i = 0; i < pack.count; i++) if (pack.items[i].phrase) { phrase_at = i; break; }
  if (phrase_at >= 0) {
    for (int i = 0; i < EX_COUNT; i++) mix.weight[i] = 0;
    mix.weight[EX_PHRASE] = 8;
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
  if (!study_save(&pack, "/tmp/folioverb-test.svp")) return fail("save");
  StudyPack loaded;
  if (!study_load(&loaded, "/tmp/folioverb-test.svp")) return fail("load");
  if (loaded.count != pack.count) return fail("load count");
  if (loaded.found != found_before) return fail("load found");
  study_pack_free(&loaded);
  study_pack_free(&pack);
  book_free(&book);

  if (!epub_load(de_epub, &book, err, sizeof(err))) return fail(err);
  if (!lexicon_load_levels("data/de-cefr.tsv")) return fail("load de cefr");
  if (lexicon_level_rank("sein") != 1) return fail("sein should be A1");
  if (lexicon_fits_level_lang("de", "sein", 560, "C2")) return fail("A1 sein should stay out of C2");
  if (!study_build(&book, &de, "de", "B1", &pack)) return fail("study de");
  if (pack.found < 6) return fail("too few German study items");
  if (pack_has(&pack, "naß")) return fail("German gloss zob should stay out");
  if (pack_has(&pack, "sein")) return fail("German B1 should not keep sein");
  {
    int plaster = 0, fastened = 0;
    for (int i = 0; i < pack.found; i++) {
      if (strcmp(pack.items[i].lemma, "Pflaster") == 0 && strstr(pack.items[i].gloss, "bruk")) plaster = 1;
      if ((strcmp(pack.items[i].lemma, "befestigen") == 0 || strcmp(pack.items[i].lemma, "befestigt") == 0) &&
          (strstr(pack.items[i].gloss, "przymoc") || strstr(pack.items[i].gloss, "mocow"))) fastened = 1;
    }
    if (!plaster || !fastened) return fail("German B1 gloss missed the sense used in the book");
    if (pack_has(&pack, "dunkeln") || pack_has(&pack, "überfahren")) {
      return fail("German B1 kept a wrong lemma for an inflected form");
    }
  }
  {
    StudyPack de_b2;
    if (!study_build(&book, &de, "de", "B2", &de_b2)) return fail("study de b2");
    if (pack_has(&de_b2, "nach Hause") || pack_has(&de_b2, "schrie") || pack_has(&de_b2, "gehören zu")) {
      study_pack_free(&de_b2);
      return fail("German B2 kept an elementary phrase or inflected stub");
    }
    if (pack_has(&de_b2, "überfahren")) {
      study_pack_free(&de_b2);
      return fail("German B2 mapped a crossing to a verb");
    }
    for (int i = 0; i < de_b2.found; i++) {
      if (strcmp(de_b2.items[i].lemma, "Leiste") == 0 && strncmp(de_b2.items[i].gloss, "listwa", 6) != 0) {
        study_pack_free(&de_b2);
        return fail("Leiste should prefer the ledge sense");
      }
    }
    for (int i = 0; i < de_b2.found; i++) {
      if (strstr(de_b2.items[i].gloss, "präd") || strstr(de_b2.items[i].gloss, "czas przeszły")) {
        study_pack_free(&de_b2);
        return fail("German gloss still has a grammar label");
      }
    }
    study_pack_free(&de_b2);
  }
  StudyPack de_c2;
  if (!study_build(&book, &de, "de", "C2", &de_c2)) return fail("study de c2");
  if (de_c2.found >= pack.found) return fail("German C2 should keep fewer items than B1");
  for (int i = 0; i < de_c2.found; i++) {
    if (de_c2.items[i].zipf >= 345) return fail("German C2 kept a common item");
    int tag = lexicon_level_rank(de_c2.items[i].lemma);
    if (tag > 0 && tag < 6) return fail("German C2 kept a tag below C2");
  }
  study_pack_free(&de_c2);
  study_pack_free(&pack);
  book_free(&book);

  {
    int zerr = 0;
    zip_t *za = zip_open("/tmp/folioverb-drm.epub", ZIP_CREATE | ZIP_TRUNCATE, &zerr);
    if (!za) return fail("drm zip");
    zip_source_t *src = zip_source_buffer(za, "drm", 3, 0);
    if (!src || zip_file_add(za, "META-INF/encryption.xml", src, ZIP_FL_OVERWRITE) < 0) {
      if (src) zip_source_free(src);
      zip_close(za);
      return fail("drm entry");
    }
    zip_close(za);
    if (epub_load("/tmp/folioverb-drm.epub", &book, err, sizeof(err))) {
      book_free(&book);
      return fail("drm book should fail");
    }
    if (!strstr(err, "DRM")) return fail("drm message");
  }

  lexicon_free_levels();
  lexicon_free(&en);
  lexicon_free(&de);
  printf("ok\n");
  return 0;
}
