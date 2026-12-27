#include "study.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void pref_default(PrefMix *mix) {
  if (!mix) return;
  for (int i = 0; i < EX_COUNT; i++) mix->weight[i] = 3;
  mix->weight[EX_MEANING] = 4;
  mix->weight[EX_CLOZE] = 4;
  mix->weight[EX_REVERSE] = 4;
  mix->weight[EX_CONTEXT] = 4;
}

void pref_from_profile(PrefMix *mix, const LearnerProfile *profile) {
  pref_default(mix);
  if (!mix || !profile || !profile->done) return;
  int primary = profile->primary;
  int secondary = profile->secondary;
  for (int pass = 0; pass < 2; pass++) {
    int type = pass == 0 ? primary : secondary;
    int boost = pass == 0 ? 4 : 2;
    if (type == MI_LING) {
      mix->weight[EX_MEANING] += boost;
      mix->weight[EX_REVERSE] += boost;
      mix->weight[EX_CLOZE] += boost;
      mix->weight[EX_CONTEXT] += boost;
    } else if (type == MI_LOGIC) {
      mix->weight[EX_MATCH] += boost;
      mix->weight[EX_ORDER] += boost;
      mix->weight[EX_CLOZE] += boost;
    } else if (type == MI_SPATIAL) {
      mix->weight[EX_GRID] += boost;
      mix->weight[EX_MATCH] += boost;
    } else if (type == MI_MUSIC) {
      mix->weight[EX_RHYTHM] += boost;
      mix->weight[EX_SEQUENCE] += boost;
    } else if (type == MI_BODY) {
      mix->weight[EX_SEQUENCE] += boost;
      mix->weight[EX_ORDER] += boost;
    } else if (type == MI_INTER) {
      mix->weight[EX_CONTEXT] += boost;
      mix->weight[EX_PHRASE] += boost;
    } else if (type == MI_INTRA) {
      mix->weight[EX_REVERSE] += boost;
      mix->weight[EX_MEANING] += boost;
    } else if (type == MI_NAT) {
      mix->weight[EX_MATCH] += boost;
      mix->weight[EX_CONTEXT] += boost;
    }
  }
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

static char *find_ci(char *hay, const char *needle) {
  if (!hay || !needle || !needle[0]) return NULL;
  size_t n = strlen(needle);
  for (char *p = hay; *p; p++) {
    if (strncasecmp(p, needle, n) == 0) return p;
  }
  return NULL;
}

static void focus_text(char *text, int cap, const char *mark) {
  if (!text || cap < 24) return;
  int len = (int)strlen(text);
  if (len <= 200) return;
  char *hit = mark && mark[0] ? find_ci(text, mark) : NULL;
  int at = hit ? (int)(hit - text) : len / 3;
  int start = at > 70 ? at - 70 : 0;
  int end = at + 110;
  if (end > len) end = len;
  while (start > 0 && text[start] != ' ') start--;
  if (start > 0) start++;
  while (end < len && text[end] && text[end] != ' ') end++;
  char rebuilt[360];
  int n = 0;
  if (start > 0) {
    rebuilt[n++] = '.';
    rebuilt[n++] = '.';
    rebuilt[n++] = '.';
    rebuilt[n++] = ' ';
  }
  int take = end - start;
  if (take > (int)sizeof(rebuilt) - n - 5) take = (int)sizeof(rebuilt) - n - 5;
  memcpy(rebuilt + n, text + start, (size_t)take);
  n += take;
  if (end < len) {
    rebuilt[n++] = ' ';
    rebuilt[n++] = '.';
    rebuilt[n++] = '.';
    rebuilt[n++] = '.';
  }
  rebuilt[n] = '\0';
  clip(text, cap, rebuilt);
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
    focus_text(out, cap, "____");
    return;
  }
  char fallback[360];
  snprintf(fallback, sizeof(fallback), "____  %s", item->sentence);
  clip(out, cap, fallback);
  focus_text(out, cap, "____");
}

static int is_vowel_char(unsigned char c) {
  return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y';
}

static int diphthong(unsigned char a, unsigned char b) {
  const char *pairs[] = {
    "ai", "ay", "au", "aw", "ea", "ee", "ei", "ey", "ie", "oa", "oe",
    "oi", "oy", "oo", "ou", "ow", "ue", "ui", "ae", "eu", NULL
  };
  for (int i = 0; pairs[i]; i++) {
    if (a == (unsigned char)pairs[i][0] && b == (unsigned char)pairs[i][1]) return 1;
  }
  return 0;
}

int study_syllables(const char *word) {
  unsigned char buf[80];
  int n = 0, count = 0;
  if (!word) return 1;
  for (const unsigned char *p = (const unsigned char *)word; *p && n < (int)sizeof(buf) - 2; p++) {
    unsigned char c = *p;
    if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
    if (c == ' ' || c == '-') {
      buf[n++] = ' ';
      continue;
    }
    if (c == 0xC3 && p[1]) {
      unsigned char u = p[1];
      if (u == 0xA4 || u == 0x84) c = 'a';
      else if (u == 0xB6 || u == 0x96) c = 'o';
      else if (u == 0xBC || u == 0x9C) c = 'u';
      else continue;
      p++;
    }
    if ((c >= 'a' && c <= 'z') || c == '\'') buf[n++] = c;
  }
  buf[n] = '\0';
  for (int i = 0; i < n; i++) {
    if (buf[i] == ' ') continue;
    if (!is_vowel_char(buf[i])) continue;
    if (i > 0 && is_vowel_char(buf[i - 1]) && diphthong(buf[i - 1], buf[i])) continue;
    if (buf[i] == 'e' && i == n - 1 && count > 0) continue;
    if (buf[i] == 'e' && i + 1 < n && buf[i + 1] == ' ' && count > 0) continue;
    count++;
  }
  return count > 0 ? count : 1;
}

static int syllable_count(const char *word) {
  if (word && strchr(word, ' ')) return 0;
  return study_syllables(word);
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

static int word_count(const char *text) {
  int n = 0, in = 0;
  for (const char *p = text ? text : ""; *p; p++) {
    if (*p == ' ') in = 0;
    else if (!in) {
      in = 1;
      n++;
    }
  }
  return n;
}

static int split_tokens(const char *text, char token[6][40]) {
  int n = 0;
  const char *p = text ? text : "";
  while (*p && n < 6) {
    while (*p == ' ') p++;
    if (!*p) break;
    int i = 0;
    while (*p && *p != ' ' && i < 39) token[n][i++] = *p++;
    token[n][i] = '\0';
    n++;
    while (*p && *p != ' ') p++;
  }
  return n;
}

static int kind_ok(const StudyItem *item, int kind) {
  if (kind == EX_PHRASE || kind == EX_ORDER) return item->phrase && word_count(item->lemma) >= 2;
  if (kind == EX_MATCH || kind == EX_GRID || kind == EX_SEQUENCE) return 0;
  return 1;
}

static int pick_kind(const StudyItem *item, const PrefMix *mix, unsigned *seed) {
  int w[EX_COUNT];
  int total = 0;
  for (int i = 0; i < EX_COUNT; i++) {
    w[i] = (mix && mix->weight[i] > 0 && kind_ok(item, i)) ? mix->weight[i] : 0;
    total += w[i];
  }
  if (total <= 0) return item->phrase ? EX_CLOZE : EX_MEANING;
  int roll = (int)(rnd(seed) % (unsigned)total);
  for (int i = 0; i < EX_COUNT; i++) {
    if (roll < w[i]) return i;
    roll -= w[i];
  }
  return EX_MEANING;
}

int study_make_kind(const StudyPack *pack, int item_index, int kind, unsigned seed, Exercise *out) {
  if (!pack || !out || item_index < 0 || item_index >= pack->count) return 0;
  memset(out, 0, sizeof(*out));
  const StudyItem *item = &pack->items[item_index];
  unsigned s = seed ? seed : 1;
  if (!kind_ok(item, kind)) kind = item->phrase ? EX_CLOZE : EX_CONTEXT;
  out->kind = kind;
  out->item_index = item_index;
  out->item_ids[0] = item_index;
  out->pair_count = 1;
  if (kind == EX_CLOZE || kind == EX_PHRASE) {
    cloze_sentence(item, out->prompt, sizeof(out->prompt));
    clip(out->hint, sizeof(out->hint), "Wybierz słowo, które uzupełnia zdanie z książki.");
    fill_distractors(pack, item_index, 1, out->choice, &out->correct, &s);
  } else if (kind == EX_REVERSE) {
    clip(out->prompt, sizeof(out->prompt), item->gloss);
    clip(out->hint, sizeof(out->hint), "Wybierz słowo z książki. Tłumaczenia nie ma obok.");
    fill_distractors(pack, item_index, 1, out->choice, &out->correct, &s);
  } else if (kind == EX_CONTEXT) {
    clip(out->prompt, sizeof(out->prompt), item->sentence);
    focus_text(out->prompt, sizeof(out->prompt), item->surface[0] ? item->surface : item->lemma);
    snprintf(out->hint, sizeof(out->hint), "Co znaczy w tym zdaniu: %s?", item->surface[0] ? item->surface : item->lemma);
    fill_distractors(pack, item_index, 0, out->choice, &out->correct, &s);
  } else if (kind == EX_ORDER) {
    out->token_count = split_tokens(item->lemma, out->token);
    for (int i = 0; i < out->token_count; i++) out->token_order[i] = i;
    for (int i = out->token_count - 1; i > 0; i--) {
      int j = (int)(rnd(&s) % (unsigned)(i + 1));
      int tmp = out->token_order[i];
      out->token_order[i] = out->token_order[j];
      out->token_order[j] = tmp;
    }
    clip(out->prompt, sizeof(out->prompt), item->gloss);
    clip(out->hint, sizeof(out->hint), "Ułóż wyrażenie z książki, tapając części we właściwej kolejności.");
  } else if (kind == EX_RHYTHM) {
    int target = syllable_count(item->lemma);
    int match = -1;
    for (int tries = 0; tries < 40 && match < 0; tries++) {
      int j = pack->count ? (int)(rnd(&s) % (unsigned)pack->count) : 0;
      if (j == item_index) continue;
      if (strcmp(pack->items[j].lemma, item->lemma) == 0) continue;
      if (syllable_count(pack->items[j].lemma) == target) match = j;
    }
    if (match < 0) {
      for (int j = 0; j < pack->count; j++) {
        if (j == item_index || strcmp(pack->items[j].lemma, item->lemma) == 0) continue;
        if (syllable_count(pack->items[j].lemma) == target) {
          match = j;
          break;
        }
      }
    }
    if (match < 0) return study_make_kind(pack, item_index, EX_MEANING, seed + 1u, out);
    if (target == 1) snprintf(out->prompt, sizeof(out->prompt), "Które słowo ma 1 sylabę?");
    else if (target >= 2 && target <= 4) snprintf(out->prompt, sizeof(out->prompt), "Które słowo ma %d sylaby?", target);
    else snprintf(out->prompt, sizeof(out->prompt), "Które słowo ma %d sylab?", target);
    clip(out->hint, sizeof(out->hint), "Policz sylaby. Właściwe słowo jest inne niż to z karty.");
    int slot = (int)(rnd(&s) % 4u);
    clip(out->choice[slot], 96, pack->items[match].lemma);
    out->correct = slot;
    int filled = 1;
    for (int tries = 0; tries < 60 && filled < 4; tries++) {
      int j = pack->count ? (int)(rnd(&s) % (unsigned)pack->count) : 0;
      if (j == item_index || j == match) continue;
      if (strcmp(pack->items[j].lemma, item->lemma) == 0) continue;
      if (syllable_count(pack->items[j].lemma) == target) continue;
      int empty = -1;
      for (int c = 0; c < 4; c++) if (!out->choice[c][0]) empty = c;
      if (empty < 0) break;
      int dup = 0;
      for (int c = 0; c < 4; c++) if (strcmp(out->choice[c], pack->items[j].lemma) == 0) dup = 1;
      if (dup) continue;
      clip(out->choice[empty], 96, pack->items[j].lemma);
      filled++;
    }
    for (int c = 0; c < 4; c++) if (!out->choice[c][0]) clip(out->choice[c], 96, "—");
  } else {
    char sentence[280];
    clip(out->prompt, sizeof(out->prompt), item->lemma);
    clip(sentence, sizeof(sentence), item->sentence);
    focus_text(sentence, sizeof(sentence), item->surface[0] ? item->surface : item->lemma);
    clip(out->hint, sizeof(out->hint), sentence);
    fill_distractors(pack, item_index, 0, out->choice, &out->correct, &s);
  }
  return 1;
}

int study_make_exercise(const StudyPack *pack, int item_index, const PrefMix *mix, unsigned seed, Exercise *out) {
  if (!pack || item_index < 0 || item_index >= pack->count) return 0;
  unsigned s = seed ? seed : 1;
  PrefMix local;
  if (mix) local = *mix;
  else pref_default(&local);
  int kind = pick_kind(&pack->items[item_index], &local, &s);
  return study_make_kind(pack, item_index, kind, seed, out);
}

static void shuffle_ids(int *ids, int n, unsigned *seed) {
  for (int i = n - 1; i > 0; i--) {
    int j = (int)(rnd(seed) % (unsigned)(i + 1));
    int tmp = ids[i];
    ids[i] = ids[j];
    ids[j] = tmp;
  }
}

int study_make_match(const StudyPack *pack, const int *ids, int n, unsigned seed, Exercise *out) {
  if (!pack || !ids || !out || n < 2) return 0;
  if (n > 4) n = 4;
  memset(out, 0, sizeof(*out));
  unsigned s = seed ? seed : 1;
  out->kind = EX_MATCH;
  out->pair_count = n;
  out->item_index = ids[0];
  int order[4] = {0, 1, 2, 3};
  shuffle_ids(order, n, &s);
  for (int i = 0; i < n; i++) {
    out->item_ids[i] = ids[i];
    clip(out->left[i], 80, pack->items[ids[i]].lemma);
    {
      char brief[36];
      const char *gloss = pack->items[ids[i]].gloss;
      int n = 0;
      while (gloss[n] && n < 30) n++;
      if (gloss[n]) {
        while (n > 12 && gloss[n] != ' ' && gloss[n] != ';' && gloss[n] != ',') n--;
        memcpy(brief, gloss, (size_t)n);
        brief[n] = '\0';
        if (n < 33) {
          brief[n++] = '.';
          brief[n++] = '.';
          brief[n++] = '.';
          brief[n] = '\0';
        }
      } else {
        clip(brief, (int)sizeof(brief), gloss);
      }
      clip(out->right[order[i]], 96, brief[0] ? brief : gloss);
    }
    out->right_of[i] = order[i];
  }
  clip(out->prompt, sizeof(out->prompt), "Dopasuj słowa do znaczeń.");
  clip(out->hint, sizeof(out->hint), "Tapnij słowo, potem jego znaczenie.");
  return 1;
}

int study_make_grid(const StudyPack *pack, const int *ids, int n, unsigned seed, Exercise *out) {
  if (!pack || !ids || !out || n < 4) return 0;
  memset(out, 0, sizeof(*out));
  unsigned s = seed ? seed : 1;
  out->kind = EX_GRID;
  out->pair_count = 4;
  out->item_index = ids[0];
  int order[4] = {0, 1, 2, 3};
  shuffle_ids(order, 4, &s);
  for (int i = 0; i < 4; i++) {
    out->item_ids[i] = ids[order[i]];
    clip(out->left[i], 80, pack->items[ids[order[i]]].lemma);
  }
  int ask = (int)(rnd(&s) % 4u);
  static const char *pos[] = { "u góry po lewej", "u góry po prawej", "na dole po lewej", "na dole po prawej" };
  snprintf(out->prompt, sizeof(out->prompt), "Które słowo było %s?", pos[ask]);
  clip(out->hint, sizeof(out->hint), "Najpierw zapamiętaj układ, potem odpowiesz z pamięci.");
  int choice_order[4] = {0, 1, 2, 3};
  shuffle_ids(choice_order, 4, &s);
  for (int i = 0; i < 4; i++) {
    clip(out->choice[i], 96, out->left[choice_order[i]]);
    if (choice_order[i] == ask) out->correct = i;
  }
  out->item_index = out->item_ids[ask];
  return 1;
}

int study_make_sequence(const StudyPack *pack, const int *ids, int n, unsigned seed, Exercise *out) {
  if (!pack || !ids || !out || n < 3) return 0;
  if (n > 4) n = 4;
  memset(out, 0, sizeof(*out));
  unsigned s = seed ? seed : 1;
  out->kind = EX_SEQUENCE;
  out->pair_count = n;
  out->token_count = n;
  out->item_index = ids[0];
  for (int i = 0; i < n; i++) {
    out->item_ids[i] = ids[i];
    clip(out->token[i], 40, pack->items[ids[i]].lemma);
    out->token_order[i] = i;
  }
  shuffle_ids(out->token_order, n, &s);
  clip(out->prompt, sizeof(out->prompt), "Zapamiętaj kolejność, potem odtwórz ją tapnięciami.");
  clip(out->hint, sizeof(out->hint), "Najpierw zobaczysz słowa, potem ułożysz je w tej samej kolejności.");
  return 1;
}

int study_batch_ids(const StudyPack *pack, int batch, int *ids, int cap) {
  int n = 0;
  int slot = 0;
  int idx;
  while ((idx = study_item_at_batch(pack, batch, slot)) >= 0 && n < cap) {
    ids[n++] = idx;
    slot++;
  }
  return n;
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
