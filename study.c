#include "study.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void pref_default(PrefMix *mix) {
  mix->meaning = 3;
  mix->cloze = 3;
  mix->phrase = 2;
  mix->reverse = 2;
}

static unsigned rnd(unsigned *seed) {
  *seed = *seed * 1664525u + 1013904223u;
  return *seed;
}

static void clip(char *dst, int cap, const char *src) {
  if (!dst || cap <= 0) return;
  if (!src) src = "";
  size_t n = strlen(src);
  if (n >= (size_t)cap) n = (size_t)cap - 1;
  memcpy(dst, src, n);
  dst[n] = '\0';
}

static int pick_kind(const StudyItem *item, const PrefMix *mix, unsigned *seed) {
  int w[4];
  w[EX_MEANING] = mix->meaning > 0 ? mix->meaning : 0;
  w[EX_CLOZE] = mix->cloze > 0 ? mix->cloze : 0;
  w[EX_PHRASE] = item->phrase && mix->phrase > 0 ? mix->phrase : 0;
  w[EX_REVERSE] = mix->reverse > 0 ? mix->reverse : 0;
  int total = w[0] + w[1] + w[2] + w[3];
  if (total <= 0) return EX_MEANING;
  int roll = (int)(rnd(seed) % (unsigned)total);
  for (int i = 0; i < 4; i++) {
    if (roll < w[i]) return i;
    roll -= w[i];
  }
  return EX_MEANING;
}

static char *find_ci(char *hay, const char *needle) {
  if (!hay || !needle || !needle[0]) return NULL;
  size_t n = strlen(needle);
  for (char *p = hay; *p; p++) {
    if (strncasecmp(p, needle, n) == 0) return p;
  }
  return NULL;
}

static void cloze_sentence(const StudyItem *item, char *out, int cap) {
  clip(out, cap, item->sentence);
  const char *needles[2] = { item->surface, item->lemma };
  for (int n = 0; n < 2; n++) {
    if (!needles[n][0]) continue;
    char *hit = find_ci(out, needles[n]);
    if (!hit) continue;
    size_t before = (size_t)(hit - out);
    size_t nlen = strlen(needles[n]);
    char rebuilt[360];
    snprintf(rebuilt, sizeof(rebuilt), "%.*s____%s", (int)before, out, hit + nlen);
    clip(out, cap, rebuilt);
    return;
  }
  char fallback[360];
  snprintf(fallback, sizeof(fallback), "____  %s", item->sentence);
  clip(out, cap, fallback);
}

static int fill_distractors(const StudyPack *pack, int item_index, int reverse, char choice[4][96], int *correct, unsigned *seed) {
  const StudyItem *item = &pack->items[item_index];
  const char *answer = reverse ? item->lemma : item->gloss;
  int slot = (int)(rnd(seed) % 4u);
  clip(choice[slot], 96, answer);
  *correct = slot;
  int used[64];
  int used_n = 0;
  used[used_n++] = item_index;
  for (int filled = 1; filled < 4; filled++) {
    int placed = 0;
    for (int tries = 0; tries < 40 && !placed; tries++) {
      int j = pack->count ? (int)(rnd(seed) % (unsigned)pack->count) : 0;
      int seen = 0;
      for (int u = 0; u < used_n; u++) if (used[u] == j) seen = 1;
      if (seen || pack->count < 2) continue;
      const char *cand = reverse ? pack->items[j].lemma : pack->items[j].gloss;
      if (!cand[0] || strcmp(cand, answer) == 0) continue;
      int empty = -1;
      for (int c = 0; c < 4; c++) if (!choice[c][0]) empty = c;
      if (empty < 0) break;
      clip(choice[empty], 96, cand);
      used[used_n++] = j;
      placed = 1;
    }
    if (!placed) {
      int empty = -1;
      for (int c = 0; c < 4; c++) if (!choice[c][0]) empty = c;
      if (empty >= 0) clip(choice[empty], 96, reverse ? "—" : "inne znaczenie");
    }
  }
  return 1;
}

int study_make_exercise(const StudyPack *pack, int item_index, const PrefMix *mix, unsigned seed, Exercise *out) {
  if (!pack || !out || item_index < 0 || item_index >= pack->count) return 0;
  memset(out, 0, sizeof(*out));
  const StudyItem *item = &pack->items[item_index];
  unsigned s = seed ? seed : 1;
  PrefMix local;
  if (mix) local = *mix;
  else pref_default(&local);
  out->kind = pick_kind(item, &local, &s);
  out->item_index = item_index;
  if (out->kind == EX_CLOZE || out->kind == EX_PHRASE) {
    cloze_sentence(item, out->prompt, sizeof(out->prompt));
    clip(out->hint, sizeof(out->hint), item->gloss);
    fill_distractors(pack, item_index, 1, out->choice, &out->correct, &s);
  } else if (out->kind == EX_REVERSE) {
    clip(out->prompt, sizeof(out->prompt), item->gloss);
    clip(out->hint, sizeof(out->hint), "Wybierz właściwe słowo.");
    fill_distractors(pack, item_index, 1, out->choice, &out->correct, &s);
  } else {
    clip(out->prompt, sizeof(out->prompt), item->lemma);
    clip(out->hint, sizeof(out->hint), item->sentence);
    fill_distractors(pack, item_index, 0, out->choice, &out->correct, &s);
  }
  return 1;
}

int study_item_at_batch(const StudyPack *pack, int batch, int slot) {
  if (!pack || batch < 0 || slot < 0) return -1;
  int seen = 0;
  int size = study_batch_size();
  int start = batch * size;
  for (int i = 0; i < pack->count; i++) {
    if (pack->items[i].known) continue;
    if (seen >= start && seen < start + size) {
      if (seen - start == slot) return i;
    }
    seen++;
  }
  return -1;
}

int study_next_in_batch(const StudyPack *pack, int batch, int after_slot) {
  int slot = after_slot + 1;
  while (study_item_at_batch(pack, batch, slot) >= 0) return slot;
  return -1;
}

int study_retry_slot(const StudyPack *pack, int batch, int after_slot) {
  int slot = after_slot + 1;
  int idx;
  while ((idx = study_item_at_batch(pack, batch, slot)) >= 0) {
    if (pack->items[idx].retry) return slot;
    slot++;
  }
  return -1;
}

void study_clear_retry(StudyPack *pack, int batch) {
  if (!pack) return;
  int slot = 0;
  int idx;
  while ((idx = study_item_at_batch(pack, batch, slot)) >= 0) {
    pack->items[idx].retry = 0;
    slot++;
  }
}

static void write_escaped(FILE *f, const char *s) {
  for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
    if (*p == '\\' || *p == '\t' || *p == '\n') fputc('\\', f);
    if (*p == '\n') fputc('n', f);
    else if (*p == '\t') fputc('t', f);
    else fputc(*p, f);
  }
}

static void read_escaped(const char *src, char *dst, int cap) {
  int o = 0;
  for (int i = 0; src[i] && o < cap - 1; i++) {
    if (src[i] == '\\' && src[i + 1]) {
      i++;
      dst[o++] = src[i] == 'n' ? '\n' : src[i] == 't' ? '\t' : src[i];
    } else dst[o++] = src[i];
  }
  dst[o] = '\0';
}

int study_save(const StudyPack *pack, const char *path) {
  FILE *f = fopen(path, "w");
  if (!f) return 0;
  fprintf(f, "SVP1\t%d\t%d\t%d\n", pack->found, pack->count, pack->full_set);
  int stored = pack->found > pack->count ? pack->found : pack->count;
  if (stored > pack->cap) stored = pack->cap;
  for (int i = 0; i < stored; i++) {
    const StudyItem *it = &pack->items[i];
    fprintf(f, "%d\t%d\t%d\t%d\t%d\t%d\t", it->zipf, it->count, it->phrase, it->known, it->wrong, it->right);
    write_escaped(f, it->lemma); fputc('\t', f);
    write_escaped(f, it->gloss); fputc('\t', f);
    write_escaped(f, it->surface); fputc('\t', f);
    write_escaped(f, it->sentence); fputc('\n', f);
  }
  fclose(f);
  return 1;
}

int study_load(StudyPack *pack, const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) return 0;
  memset(pack, 0, sizeof(*pack));
  char line[1024];
  if (!fgets(line, sizeof(line), f) || strncmp(line, "SVP1", 4) != 0) {
    fclose(f);
    return 0;
  }
  int found = 0, count = 0, full = 0;
  sscanf(line, "SVP1\t%d\t%d\t%d", &found, &count, &full);
  pack->found = found;
  pack->full_set = full;
  while (fgets(line, sizeof(line), f)) {
    if (pack->count >= pack->cap) {
      int ncap = pack->cap ? pack->cap * 2 : 32;
      StudyItem *grown = (StudyItem *)realloc(pack->items, sizeof(StudyItem) * (size_t)ncap);
      if (!grown) break;
      pack->items = grown;
      pack->cap = ncap;
    }
    StudyItem *it = &pack->items[pack->count];
    memset(it, 0, sizeof(*it));
    char *parts[10];
    int n = 0;
    char *save = NULL;
    for (char *tok = strtok_r(line, "\t\n", &save); tok && n < 10; tok = strtok_r(NULL, "\t\n", &save)) {
      parts[n++] = tok;
    }
    if (n < 10) continue;
    it->zipf = (short)atoi(parts[0]);
    it->count = atoi(parts[1]);
    it->phrase = atoi(parts[2]);
    it->known = atoi(parts[3]);
    it->wrong = atoi(parts[4]);
    it->right = atoi(parts[5]);
    read_escaped(parts[6], it->lemma, sizeof(it->lemma));
    read_escaped(parts[7], it->gloss, sizeof(it->gloss));
    read_escaped(parts[8], it->surface, sizeof(it->surface));
    read_escaped(parts[9], it->sentence, sizeof(it->sentence));
    pack->count++;
  }
  fclose(f);
  if (found < pack->count) found = pack->count;
  pack->found = found;
  if (count > 0 && count < pack->count) pack->count = count;
  pack->full_set = full;
  return pack->count > 0;
}
