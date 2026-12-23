#include "analyze.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define BATCH_SIZE 10
#define SHORT_SET 40

static char *xstrdup(const char *s) {
  size_t n = strlen(s ? s : "");
  char *out = (char *)malloc(n + 1);
  if (!out) return NULL;
  memcpy(out, s ? s : "", n + 1);
  return out;
}

static int utf8_len(unsigned char c) {
  if (c < 0x80) return 1;
  if ((c & 0xE0) == 0xC0) return 2;
  if ((c & 0xF0) == 0xE0) return 3;
  if ((c & 0xF8) == 0xF0) return 4;
  return 1;
}

static int is_letter_byte(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80;
}

static char **tokenize(const char *text, int *count_out) {
  int cap = 32, count = 0;
  char **tokens = (char **)malloc(sizeof(char *) * (size_t)cap);
  if (!tokens) return NULL;
  const unsigned char *p = (const unsigned char *)(text ? text : "");
  while (*p) {
    while (*p && (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r')) p++;
    if (!*p) break;
    const unsigned char *start = p;
    if (is_letter_byte(*p)) {
      while (*p) {
        if (is_letter_byte(*p)) {
          p += utf8_len(*p);
          continue;
        }
        if ((*p == '\'' || *p == 0xE2) && p[1]) {
          if (*p == '\'') {
            p++;
            continue;
          }
          if (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0x99) {
            p += 3;
            continue;
          }
        }
        break;
      }
    } else if (*p >= '0' && *p <= '9') {
      while (*p >= '0' && *p <= '9') p++;
    } else {
      p += utf8_len(*p);
    }
    int len = (int)(p - start);
    char *tok = (char *)malloc((size_t)len + 1);
    if (!tok) break;
    memcpy(tok, start, (size_t)len);
    tok[len] = '\0';
    if (count >= cap) {
      cap *= 2;
      char **grown = (char **)realloc(tokens, sizeof(char *) * (size_t)cap);
      if (!grown) {
        free(tok);
        break;
      }
      tokens = grown;
    }
    tokens[count++] = tok;
  }
  *count_out = count;
  return tokens;
}

static void free_tokens(char **tokens, int count) {
  for (int i = 0; i < count; i++) free(tokens[i]);
  free(tokens);
}

static int starts_upper_name(const char *token) {
  if (!token || !token[0]) return 0;
  const unsigned char *p = (const unsigned char *)token;
  if (*p >= 'A' && *p <= 'Z') {
    p++;
  } else if (p[0] == 0xC3 && p[1] >= 0x80 && p[1] <= 0x9E && p[1] != 0x97) {
    p += 2;
  } else {
    return 0;
  }
  if (!*p) return 0;
  while (*p) {
    if (*p == '\'' || (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0x99)) break;
    if (*p >= 'A' && *p <= 'Z') return 0;
    if (p[0] == 0xC3 && p[1] >= 0x80 && p[1] <= 0x9E && p[1] != 0x97) return 0;
    if (!((*p >= 'a' && *p <= 'z') || *p >= 0x80)) return 0;
    p += utf8_len(*p);
  }
  return 1;
}

static void bare_name(const char *token, char *out, int cap) {
  snprintf(out, (size_t)cap, "%s", token ? token : "");
  size_t n = strlen(out);
  if (n >= 2 && out[n - 2] == '\'' && out[n - 1] == 's') out[n - 2] = '\0';
  if (n >= 4 && (unsigned char)out[n - 4] == 0xE2 && (unsigned char)out[n - 3] == 0x80 &&
      (unsigned char)out[n - 2] == 0x99 && out[n - 1] == 's') {
    out[n - 4] = '\0';
  }
}

static int name_gloss(const char *gloss) {
  if (!gloss) return 0;
  if (strncasecmp(gloss, "nazwa", 5) == 0) return 1;
  if (strncasecmp(gloss, "imię", 5) == 0 || strncasecmp(gloss, "imie", 4) == 0) return 1;
  if (strncasecmp(gloss, "nazwisko", 8) == 0) return 1;
  return strstr(gloss, "imię") != NULL;
}

typedef struct {
  char **items;
  int count;
  int cap;
} NameSet;

static int name_has(const NameSet *set, const char *name) {
  for (int i = 0; i < set->count; i++) {
    if (strcmp(set->items[i], name) == 0) return 1;
  }
  return 0;
}

static void name_add(NameSet *set, const char *name) {
  if (!name || !name[0] || name_has(set, name)) return;
  if (set->count >= set->cap) {
    int ncap = set->cap ? set->cap * 2 : 16;
    char **grown = (char **)realloc(set->items, sizeof(char *) * (size_t)ncap);
    if (!grown) return;
    set->items = grown;
    set->cap = ncap;
  }
  set->items[set->count++] = xstrdup(name);
}

static const char *block_text(const Block *block) {
  if (!block || block->count < 1 || !block->pieces) return "";
  return block->pieces[0].text ? block->pieces[0].text : "";
}

static void collect_names(const Book *book, const char *lang, NameSet *set) {
  for (int c = 0; c < book->count; c++) {
    for (int b = 0; b < book->chapters[c].count; b++) {
      int n = 0;
      char **tokens = tokenize(block_text(&book->chapters[c].blocks[b]), &n);
      if (!tokens) continue;
      for (int i = 0; i < n; i++) {
        const char *prev = i ? tokens[i - 1] : "";
        int sentence_start = i == 0 || strcmp(prev, ".") == 0 || strcmp(prev, "!") == 0 || strcmp(prev, "?") == 0;
        if (!starts_upper_name(tokens[i])) continue;
        char bare[96];
        bare_name(tokens[i], bare, sizeof(bare));
        if (strcmp(lang, "en") == 0 && !sentence_start) name_add(set, bare);
        if (strcmp(lang, "de") == 0 && i > 0 && starts_upper_name(prev) && !sentence_start) name_add(set, bare);
      }
      free_tokens(tokens, n);
    }
  }
}

static int german_separable(const Lexicon *lex, char **tokens, int count, int index, const LexEntry **entry_out, char *lemma, int lemma_cap) {
  static const char *prefs[] = { "ab", "an", "auf", "aus", "bei", "ein", "mit", "nach", "vor", "zu", "zurück", "fest", "her", "hin" };
  if (!tokens[index] || !tokens[index][0]) return 0;
  for (const unsigned char *p = (const unsigned char *)tokens[index]; *p; p++) {
    if (*p < 0x80 && !((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z'))) return 0;
  }
  for (int j = index + 1; j < count && j < index + 8; j++) {
    int known = 0;
    for (int p = 0; p < 14; p++) if (strcasecmp(tokens[j], prefs[p]) == 0) known = 1;
    if (!known) continue;
    const char *next = (j + 1 < count) ? tokens[j + 1] : "";
    if (next[0] && strcmp(next, ",") != 0 && strcmp(next, ".") != 0 && strcmp(next, ";") != 0 &&
        strcmp(next, ":") != 0 && strcmp(next, "!") != 0 && strcmp(next, "?") != 0) {
      continue;
    }
    char joined[160];
    char verb[96];
    lexicon_lower(tokens[index], verb, sizeof(verb));
    snprintf(joined, sizeof(joined), "%s%s", tokens[j], verb);
    const LexEntry *hit = lexicon_lookup(lex, joined, lemma, lemma_cap);
    if (!hit) {
      snprintf(joined, sizeof(joined), "%s%s", verb, tokens[j]);
      hit = lexicon_lookup(lex, joined, lemma, lemma_cap);
    }
    if (hit) {
      *entry_out = hit;
      return 1;
    }
  }
  return 0;
}

void book_free(Book *book) {
  if (!book) return;
  for (int c = 0; c < book->count; c++) {
    for (int b = 0; b < book->chapters[c].count; b++) {
      for (int p = 0; p < book->chapters[c].blocks[b].count; p++) {
        free(book->chapters[c].blocks[b].pieces[p].text);
        free(book->chapters[c].blocks[b].pieces[p].lemma);
        free(book->chapters[c].blocks[b].pieces[p].meaning);
      }
      free(book->chapters[c].blocks[b].pieces);
    }
    free(book->chapters[c].blocks);
    free(book->chapters[c].title);
  }
  free(book->chapters);
  free(book->title);
  memset(book, 0, sizeof(*book));
}

void study_pack_free(StudyPack *pack) {
  if (!pack) return;
  free(pack->items);
  memset(pack, 0, sizeof(*pack));
}

static int pack_find(const StudyPack *pack, const char *lemma) {
  for (int i = 0; i < pack->count; i++) {
    if (strcmp(pack->items[i].lemma, lemma) == 0) return i;
  }
  return -1;
}

static void clip_copy(char *dst, int cap, const char *src) {
  snprintf(dst, (size_t)cap, "%s", src ? src : "");
}

static void sentence_clip(char *dst, int cap, const char *src) {
  clip_copy(dst, cap, src);
  if ((int)strlen(dst) < cap - 1) return;
  int cut = cap - 4;
  while (cut > 24 && dst[cut] != ' ') cut--;
  if (cut <= 24) cut = cap - 4;
  dst[cut] = '.';
  dst[cut + 1] = '.';
  dst[cut + 2] = '.';
  dst[cut + 3] = '\0';
}

static int gloss_usable(const char *gloss) {
  if (!gloss || !gloss[0] || name_gloss(gloss)) return 0;
  if (strncasecmp(gloss, "prep_phrase", 11) == 0) return 0;
  if (strncasecmp(gloss, "adv_phrase", 10) == 0) return 0;
  if (strncasecmp(gloss, "adj_phrase", 10) == 0) return 0;
  if (strncasecmp(gloss, "noun_phrase", 11) == 0) return 0;
  if (strncasecmp(gloss, "verb_phrase", 11) == 0) return 0;
  if (strcasecmp(gloss, "prep_phrase") == 0 || strcasecmp(gloss, "adv_phrase") == 0) return 0;
  if (strncasecmp(gloss, "verb ", 5) == 0) return 0;
  if (strncasecmp(gloss, "noun ", 5) == 0) return 0;
  if (strncasecmp(gloss, "noun,", 5) == 0) return 0;
  return 1;
}

static int phrase_wanted(const LexEntry *entry) {
  if (!entry || !gloss_usable(entry->gloss)) return 0;
  if (entry->key && entry->key[0] >= '0' && entry->key[0] <= '9') return 0;
  return strchr(entry->key, ' ') != NULL;
}

static int pack_add(StudyPack *pack, const char *lemma, const char *gloss, const char *surface,
                    const char *sentence, short zipf, int phrase) {
  int found = pack_find(pack, lemma);
  if (found >= 0) {
    pack->items[found].count++;
    return 1;
  }
  if (pack->count >= pack->cap) {
    int ncap = pack->cap ? pack->cap * 2 : 32;
    StudyItem *grown = (StudyItem *)realloc(pack->items, sizeof(StudyItem) * (size_t)ncap);
    if (!grown) return 0;
    pack->items = grown;
    pack->cap = ncap;
  }
  StudyItem *item = &pack->items[pack->count++];
  memset(item, 0, sizeof(*item));
  clip_copy(item->lemma, sizeof(item->lemma), lemma);
  clip_copy(item->gloss, sizeof(item->gloss), gloss);
  clip_copy(item->surface, sizeof(item->surface), surface);
  sentence_clip(item->sentence, sizeof(item->sentence), sentence);
  item->zipf = zipf;
  item->count = 1;
  item->phrase = phrase;
  return 1;
}

static int cmp_item(const void *a, const void *b) {
  const StudyItem *ia = (const StudyItem *)a;
  const StudyItem *ib = (const StudyItem *)b;
  if (ia->score != ib->score) return ib->score - ia->score;
  return strcmp(ia->lemma, ib->lemma);
}

static int level_is_high(const char *level) {
  return level && (strcmp(level, "C1") == 0 || strcmp(level, "C2") == 0);
}

int study_build(const Book *book, const Lexicon *lex, const char *lang, const char *level, StudyPack *pack) {
  memset(pack, 0, sizeof(*pack));
  if (!book || !lex) return 0;
  NameSet names = {0};
  collect_names(book, lang, &names);
  for (int c = 0; c < book->count; c++) {
    for (int b = 0; b < book->chapters[c].count; b++) {
      const char *text = block_text(&book->chapters[c].blocks[b]);
      int n = 0;
      char **tokens = tokenize(text, &n);
      if (!tokens) continue;
      for (int i = 0; i < n; i++) {
        int plen = 0;
        const LexEntry *phrase = lexicon_phrase_at(lex, tokens, n, i, &plen);
        if (phrase && phrase_wanted(phrase)) {
          char surface[80];
          surface[0] = '\0';
          for (int k = 0; k < plen; k++) {
            if (k) strncat(surface, " ", sizeof(surface) - strlen(surface) - 1);
            strncat(surface, tokens[i + k], sizeof(surface) - strlen(surface) - 1);
          }
          pack_add(pack, phrase->key, phrase->gloss, surface, text, phrase->zipf, 1);
          i += plen - 1;
          continue;
        }
        char bare[96];
        bare_name(tokens[i], bare, sizeof(bare));
        if (name_has(&names, bare) || name_has(&names, tokens[i])) continue;
        if (strcmp(lang, "de") == 0 && i > 0 && starts_upper_name(tokens[i]) && starts_upper_name(tokens[i - 1])) continue;
        char lemma[128];
        const LexEntry *entry = lexicon_lookup(lex, tokens[i], lemma, sizeof(lemma));
        if (entry && !gloss_usable(entry->gloss)) continue;
        if (strcmp(lang, "de") == 0) {
          const LexEntry *sep = NULL;
          char sep_lemma[128];
          if (german_separable(lex, tokens, n, i, &sep, sep_lemma, sizeof(sep_lemma)) &&
              lexicon_is_hard(sep, level)) {
            entry = sep;
            snprintf(lemma, sizeof(lemma), "%s", sep_lemma);
          }
        }
        int letter = tokens[i][0] && ((unsigned char)tokens[i][0] >= 0x80 || isalpha((unsigned char)tokens[i][0]));
        if (entry && letter && gloss_usable(entry->gloss) && lexicon_is_hard(entry, level)) {
          pack_add(pack, lemma, entry->gloss, tokens[i], text, entry->zipf, strchr(lemma, ' ') != NULL);
        }
      }
      free_tokens(tokens, n);
    }
  }
  for (int i = 0; i < names.count; i++) free(names.items[i]);
  free(names.items);

  for (int i = 0; i < pack->count; i++) {
    StudyItem *item = &pack->items[i];
    int rarity = 620 - item->zipf;
    if (rarity < 40) rarity = 40;
    item->score = rarity + item->count * 18;
    if (item->phrase) item->score += level_is_high(level) ? 140 : 80;
  }
  if (pack->count > 1) qsort(pack->items, (size_t)pack->count, sizeof(StudyItem), cmp_item);
  pack->found = pack->count;
  pack->full_set = 0;
  if (pack->found > SHORT_SET) pack->count = SHORT_SET;
  return 1;
}

int study_apply_set(StudyPack *pack, int full_set) {
  if (!pack) return 0;
  pack->full_set = full_set ? 1 : 0;
  pack->count = (!full_set && pack->found > SHORT_SET) ? SHORT_SET : pack->found;
  return 1;
}

int study_active_count(const StudyPack *pack) {
  int n = 0;
  if (!pack) return 0;
  for (int i = 0; i < pack->count; i++) if (!pack->items[i].known) n++;
  return n;
}

int study_batch_size(void) { return BATCH_SIZE; }

int study_batch_count(const StudyPack *pack) {
  int active = study_active_count(pack);
  int size = BATCH_SIZE;
  if (active <= 0) return 0;
  return (active + size - 1) / size;
}
