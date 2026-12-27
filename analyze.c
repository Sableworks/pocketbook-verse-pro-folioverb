#include "analyze.h"
#include "gloss.h"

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

static int phrase_wanted(const LexEntry *entry) {
  if (!entry || !gloss_usable(entry->gloss)) return 0;
  if (entry->key && entry->key[0] >= '0' && entry->key[0] <= '9') return 0;
  return strchr(entry->key, ' ') != NULL;
}

static int level_want(const char *level) {
  if (level && strcmp(level, "B2") == 0) return 4;
  if (level && strcmp(level, "C1") == 0) return 5;
  if (level && strcmp(level, "C2") == 0) return 6;
  return 3;
}

static int english_stem(const char *token, char *out, int cap) {
  char low[96];
  int n;
  if (!token || !out || cap < 4) return 0;
  n = (int)strlen(token);
  if (n >= (int)sizeof(low)) n = (int)sizeof(low) - 1;
  for (int i = 0; i < n; i++) {
    unsigned char c = (unsigned char)token[i];
    low[i] = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
  }
  low[n] = '\0';
  if (n > 4 && strcmp(low + n - 3, "ies") == 0) {
    snprintf(out, (size_t)cap, "%.*sy", n - 3, low);
    return 1;
  }
  if (n > 4 && strcmp(low + n - 3, "ing") == 0) {
    int stem = n - 3;
    if (stem > 2 && low[stem - 1] == low[stem - 2]) stem--;
    else if (stem > 1 && low[stem - 1] != 'e') {
      snprintf(out, (size_t)cap, "%.*se", stem, low);
      return 1;
    }
    snprintf(out, (size_t)cap, "%.*s", stem, low);
    return 1;
  }
  if (n > 3 && strcmp(low + n - 2, "ed") == 0) {
    int stem = n - 2;
    if (stem > 2 && low[stem - 1] == low[stem - 2]) stem--;
    snprintf(out, (size_t)cap, "%.*s", stem, low);
    if (stem > 1) return 1;
  }
  if (n > 4 && (strcmp(low + n - 2, "er") == 0 || strcmp(low + n - 3, "est") == 0)) {
    int cut = low[n - 1] == 't' ? 3 : 2;
    snprintf(out, (size_t)cap, "%.*s", n - cut, low);
    return 1;
  }
  if (n > 3 && low[n - 1] == 's' && low[n - 2] != 's') {
    snprintf(out, (size_t)cap, "%.*s", n - 1, low);
    return 1;
  }
  return 0;
}

static int phrase_below_level(const Lexicon *lex, const char *phrase, int want) {
  char copy[160];
  int words = 0, below = 0;
  if (!lex || !phrase || !strchr(phrase, ' ')) return 0;
  snprintf(copy, sizeof(copy), "%s", phrase);
  for (char *tok = strtok(copy, " "); tok; tok = strtok(NULL, " ")) {
    char lemma[128];
    const LexEntry *entry = lexicon_lookup(lex, tok, lemma, sizeof(lemma));
    int tag = lexicon_level_rank(entry ? lemma : tok);
    words++;
    if (tag > 0 && tag < want) below++;
    else if (entry && tag == 0 && entry->zipf >= 520) below++;
  }
  return words >= 2 && below == words;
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

static void ascii_lower_copy(const char *token, char *out, int cap) {
  int n = 0;
  if (!out || cap < 1) return;
  if (!token) {
    out[0] = '\0';
    return;
  }
  while (token[n] && n < cap - 1) {
    unsigned char c = (unsigned char)token[n];
    out[n] = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    n++;
  }
  out[n] = '\0';
}

static const LexEntry *prefer_english_stem(const Lexicon *lex, const char *token, const LexEntry *entry,
                                           char *lemma, int lemma_cap) {
  char low[96], stem[96], resolved[128];
  int len;
  if (!entry || !token || !lemma) return entry;
  ascii_lower_copy(token, low, (int)sizeof(low));
  len = (int)strlen(low);
  if (strcmp(lemma, low) != 0 || !english_stem(token, stem, sizeof(stem))) return entry;
  const LexEntry *found = lexicon_word(lex, stem);
  if (!found && stem[0] && stem[strlen(stem) - 1] == 'e') {
    stem[strlen(stem) - 1] = '\0';
    found = lexicon_word(lex, stem);
  }
  if (!found) found = lexicon_lookup(lex, stem, resolved, sizeof(resolved));
  else snprintf(resolved, sizeof(resolved), "%s", found->key);
  if (found && strcmp(resolved, low) != 0 &&
      (found->zipf >= entry->zipf || (len > 3 && strcmp(low + len - 3, "ing") == 0))) {
    snprintf(lemma, (size_t)lemma_cap, "%s", resolved);
    return found;
  }
  return entry;
}

static int take_german_adjective(const Lexicon *lex, const char *stem, const LexEntry **entry, char *lemma, int lemma_cap) {
  char resolved[128];
  const LexEntry *adj = lexicon_lookup(lex, stem, resolved, sizeof(resolved));
  if (!adj || !gloss_has_pos(adj->gloss, POS_ADJ)) return 0;
  *entry = adj;
  snprintf(lemma, (size_t)lemma_cap, "%s", resolved[0] ? resolved : stem);
  return 1;
}

static const LexEntry *repair_german(const Lexicon *lex, char **tokens, int count, int index,
                                     const LexEntry *entry, char *lemma, int lemma_cap) {
  char low[96];
  lexicon_lower(tokens[index], low, sizeof(low));
  if (entry && german_capital(tokens[index]) && !german_capital(lemma) && strcmp(lemma, low) != 0) {
    entry = NULL;
  }
  if ((!entry || !entry->gloss || !gloss_has_pos(entry->gloss, POS_ADJ)) &&
      index + 1 < count && tokens[index + 1][0] >= 'A' && tokens[index + 1][0] <= 'Z' &&
      tokens[index][0] >= 'a' && tokens[index][0] <= 'z') {
    int ln = (int)strlen(low);
    const char *cuts[] = { "en", "em", "er", "es", "e" };
    for (int c = 0; c < 5; c++) {
      char stem[96];
      int cut = (int)strlen(cuts[c]);
      if (ln <= cut + 2 || strcmp(low + ln - cut, cuts[c]) != 0) continue;
      snprintf(stem, sizeof(stem), "%.*s", ln - cut, low);
      if (take_german_adjective(lex, stem, &entry, lemma, lemma_cap)) break;
      {
        int sn = (int)strlen(stem);
        if (sn > 2 && (stem[sn - 1] == 'l' || stem[sn - 1] == 'r' || stem[sn - 1] == 'n')) {
          char grown[96];
          snprintf(grown, sizeof(grown), "%.*se%c", sn - 1, stem, stem[sn - 1]);
          if (take_german_adjective(lex, grown, &entry, lemma, lemma_cap)) break;
        }
      }
    }
  }
  if (tokens[index][0] >= 'a' && tokens[index][0] <= 'z' &&
      (!entry || !entry->gloss || !gloss_usable(entry->gloss) || sense_bad(entry->gloss, (int)strlen(entry->gloss))) &&
      strlen(entry ? lemma : low) > 4) {
    const char *base = entry ? lemma : low;
    int ln = (int)strlen(base);
    if (base[ln - 1] == 't') {
      char inf[96], resolved[128];
      snprintf(inf, sizeof(inf), "%.*sen", ln - 1, base);
      const LexEntry *verb = lexicon_lookup(lex, inf, resolved, sizeof(resolved));
      if (verb && gloss_usable(verb->gloss)) {
        entry = verb;
        snprintf(lemma, (size_t)lemma_cap, "%s", resolved[0] ? resolved : inf);
      }
    }
  }
  return entry;
}

static int resolve_base_lemma(const Lexicon *lex, const LexEntry **entry, char *lemma, int lemma_cap) {
  char base[64], resolved[128];
  if (!*entry || !(*entry)->gloss || !gloss_base_lemma((*entry)->gloss, base, sizeof(base))) return 1;
  const LexEntry *found = lexicon_lookup(lex, base, resolved, sizeof(resolved));
  if (!found) return 0;
  *entry = found;
  snprintf(lemma, (size_t)lemma_cap, "%s", resolved[0] ? resolved : base);
  return 1;
}

static int book_raw_gloss(const char *lemma, const char *raw, const char **out) {
  *out = raw;
  if (strcasecmp(lemma, "Leiste") == 0 && strstr(raw, "pachwina") && strstr(raw, "listwa")) {
    *out = "listwa; krajka";
  }
  if (strcasecmp(lemma, "cabinet") == 0 && strstr(*out, "rada ministrów")) {
    if (strstr(*out, "szaf")) *out = "szafka, szafa";
    else return 0;
  }
  return 1;
}

static int retry_german_participle(const Lexicon *lex, const char *lang, const char *surface,
                                   const LexEntry **entry, char *lemma, int lemma_cap, char *gloss, int gloss_cap) {
  char inf[96], resolved[128];
  if (gloss_usable(gloss) || strcmp(lang, "de") != 0) return 1;
  if (!surface || surface[0] < 'a' || surface[0] > 'z' || !lemma[0] || lemma[strlen(lemma) - 1] != 't') return 1;
  snprintf(inf, sizeof(inf), "%.*sen", (int)strlen(lemma) - 1, lemma);
  const LexEntry *verb = lexicon_lookup(lex, inf, resolved, sizeof(resolved));
  if (!verb) return 1;
  snprintf(lemma, (size_t)lemma_cap, "%s", resolved[0] ? resolved : inf);
  study_gloss(lemma, verb->gloss, gloss, gloss_cap, POS_VERB);
  *entry = verb;
  return 1;
}

static void add_phrase(StudyPack *pack, const Lexicon *lex, const char *lang, const char *level,
                       char **tokens, int index, int plen, const LexEntry *phrase, const char *text) {
  char surface[80];
  char gloss[96];
  if (!phrase || !phrase_wanted(phrase) ||
      !lexicon_fits_level_lang(lang, phrase->key, phrase->zipf, level) ||
      phrase_below_level(lex, phrase->key, level_want(level))) {
    return;
  }
  surface[0] = '\0';
  for (int k = 0; k < plen; k++) {
    if (k) strncat(surface, " ", sizeof(surface) - strlen(surface) - 1);
    strncat(surface, tokens[index + k], sizeof(surface) - strlen(surface) - 1);
  }
  study_gloss(phrase->key, phrase->gloss, gloss, sizeof(gloss), POS_ANY);
  if (gloss_usable(gloss)) pack_add(pack, phrase->key, gloss, surface, text, phrase->zipf, 1);
}

static void score_pack(StudyPack *pack, const char *level) {
  int want = level_want(level);
  int target = 420;
  if (want == 4) target = 370;
  else if (want == 5) target = 320;
  else if (want == 6) target = 270;
  for (int i = 0; i < pack->count; i++) {
    StudyItem *item = &pack->items[i];
    int tag = lexicon_level_rank(item->lemma);
    int dist;
    if (tag > 0) dist = (tag - want) * 40;
    else {
      int z = item->zipf ? item->zipf : 250;
      dist = z > target ? z - target : target - z;
    }
    if (dist < 0) dist = 0;
    item->score = 520 - dist + item->count * 14;
    if (item->phrase) item->score += 24;
  }
  if (pack->count > 1) qsort(pack->items, (size_t)pack->count, sizeof(StudyItem), cmp_item);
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
        if (phrase && phrase_wanted(phrase) && lexicon_fits_level_lang(lang, phrase->key, phrase->zipf, level) &&
            !phrase_below_level(lex, phrase->key, level_want(level))) {
          add_phrase(pack, lex, lang, level, tokens, i, plen, phrase, text);
          i += plen - 1;
          continue;
        }
        char bare[96];
        bare_name(tokens[i], bare, sizeof(bare));
        if (name_has(&names, bare) || name_has(&names, tokens[i])) continue;
        if (strcmp(lang, "de") == 0 && i > 0 && starts_upper_name(tokens[i]) && starts_upper_name(tokens[i - 1])) continue;
        char lemma[128];
        const LexEntry *entry = lexicon_lookup(lex, tokens[i], lemma, sizeof(lemma));
        if (entry && strcmp(lang, "en") == 0) entry = prefer_english_stem(lex, tokens[i], entry, lemma, (int)sizeof(lemma));
        if (strcmp(lang, "de") == 0) entry = repair_german(lex, tokens, n, i, entry, lemma, (int)sizeof(lemma));
        if (!resolve_base_lemma(lex, &entry, lemma, (int)sizeof(lemma))) continue;
        if (entry && !gloss_usable(entry->gloss)) continue;
        if (strcmp(lang, "de") == 0) {
          const LexEntry *sep = NULL;
          char sep_lemma[128];
          if (entry && german_separable(lex, tokens, n, i, &sep, sep_lemma, sizeof(sep_lemma)) &&
              lexicon_fits_level_lang(lang, sep->key, sep->zipf, level)) {
            entry = sep;
            snprintf(lemma, sizeof(lemma), "%s", sep_lemma);
          }
        }
        int letter = tokens[i][0] && ((unsigned char)tokens[i][0] >= 0x80 || isalpha((unsigned char)tokens[i][0]));
        if (entry && letter && gloss_usable(entry->gloss) &&
            lexicon_fits_level_lang(lang, lemma, entry->zipf, level)) {
          char gloss[96];
          const char *raw = entry->gloss;
          if (!book_raw_gloss(lemma, raw, &raw)) continue;
          study_gloss(lemma, raw, gloss, sizeof(gloss), guess_pos(lang, raw, lemma, tokens, n, i));
          retry_german_participle(lex, lang, tokens[i], &entry, lemma, (int)sizeof(lemma), gloss, (int)sizeof(gloss));
          if (gloss_usable(gloss)) pack_add(pack, lemma, gloss, tokens[i], text, entry->zipf, strchr(lemma, ' ') != NULL);
        }
      }
      free_tokens(tokens, n);
    }
  }
  for (int i = 0; i < names.count; i++) free(names.items[i]);
  free(names.items);
  score_pack(pack, level);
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
