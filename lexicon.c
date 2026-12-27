#include "lexicon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
  const unsigned char *p;
  const unsigned char *end;
} Cursor;

static int cur_u16(Cursor *c, unsigned *out) {
  if (c->p + 2 > c->end) return 0;
  *out = (unsigned)c->p[0] | ((unsigned)c->p[1] << 8);
  c->p += 2;
  return 1;
}

static int cur_u32(Cursor *c, unsigned *out) {
  if (c->p + 4 > c->end) return 0;
  *out = (unsigned)c->p[0] | ((unsigned)c->p[1] << 8) | ((unsigned)c->p[2] << 16) | ((unsigned)c->p[3] << 24);
  c->p += 4;
  return 1;
}

static int utf8_len(unsigned char c) {
  if (c < 0x80) return 1;
  if ((c & 0xE0) == 0xC0) return 2;
  if ((c & 0xF0) == 0xE0) return 3;
  if ((c & 0xF8) == 0xF0) return 4;
  return 1;
}

void lexicon_lower(const char *src, char *dst, int cap) {
  int o = 0;
  const unsigned char *p = (const unsigned char *)(src ? src : "");
  while (*p && o < cap - 1) {
    if (*p >= 'A' && *p <= 'Z') {
      dst[o++] = (char)(*p + 32);
      p++;
      continue;
    }
    if (p[0] == 0xC3 && p[1]) {
      unsigned char b = p[1];
      if (b >= 0x80 && b <= 0x96 && b != 0x87) b = (unsigned char)(b + 0x20);
      else if (b >= 0x98 && b <= 0x9E) b = (unsigned char)(b + 0x20);
      if (o + 2 >= cap) break;
      dst[o++] = (char)0xC3;
      dst[o++] = (char)b;
      p += 2;
      continue;
    }
    int n = utf8_len(*p);
    if (o + n >= cap) break;
    for (int i = 0; i < n && p[i]; i++) dst[o++] = (char)p[i];
    p += n;
  }
  dst[o] = '\0';
}

static void title_copy(const char *src, char *dst, int cap) {
  lexicon_lower(src, dst, cap);
  if (dst[0] >= 'a' && dst[0] <= 'z') dst[0] = (char)(dst[0] - 32);
  else if ((unsigned char)dst[0] == 0xC3 && dst[1]) {
    unsigned char b = (unsigned char)dst[1];
    if (b >= 0xA0 && b <= 0xB6 && b != 0xA7) dst[1] = (char)(b - 0x20);
    else if (b >= 0xB8 && b <= 0xBE) dst[1] = (char)(b - 0x20);
  }
}

static int cmp_entry(const void *a, const void *b) {
  return strcmp(((const LexEntry *)a)->key, ((const LexEntry *)b)->key);
}

static int cmp_form(const void *a, const void *b) {
  return strcmp(((const LexForm *)a)->key, ((const LexForm *)b)->key);
}

static const LexEntry *find_entry(const LexEntry *items, int count, const char *key) {
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(items[mid].key, key);
    if (c == 0) return &items[mid];
    if (c < 0) lo = mid + 1;
    else hi = mid - 1;
  }
  return NULL;
}

static const LexForm *find_form(const LexForm *items, int count, const char *key) {
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(items[mid].key, key);
    if (c == 0) return &items[mid];
    if (c < 0) lo = mid + 1;
    else hi = mid - 1;
  }
  return NULL;
}

static char *arena_dup(Lexicon *lex, const char *src, size_t n) {
  if (lex->arena_used + n + 1 > lex->arena_cap) return NULL;
  char *out = lex->arena + lex->arena_used;
  memcpy(out, src, n);
  out[n] = '\0';
  lex->arena_used += n + 1;
  return out;
}

static char *cur_arena_str(Lexicon *lex, Cursor *c) {
  unsigned len = 0;
  if (!cur_u16(c, &len) || c->p + len > c->end) return NULL;
  char *s = arena_dup(lex, (const char *)c->p, len);
  c->p += len;
  return s;
}

static int skip_entry(Cursor *cur, size_t *total, int with_zipf) {
  unsigned len = 0;
  if (!cur_u16(cur, &len) || cur->p + len > cur->end) return 0;
  *total += len + 1;
  cur->p += len;
  if (!cur_u16(cur, &len) || cur->p + len > cur->end) return 0;
  *total += len + 1;
  cur->p += len;
  if (with_zipf) {
    if (cur->p + 2 > cur->end) return 0;
    cur->p += 2;
  }
  return 1;
}

static size_t measure_strings(const unsigned char *data, size_t size, unsigned words, unsigned forms, unsigned phrases) {
  Cursor cur = { data + 20, data + size };
  size_t total = 0;
  for (unsigned i = 0; i < words; i++) {
    if (!skip_entry(&cur, &total, 1)) return 0;
  }
  for (unsigned i = 0; i < forms; i++) {
    if (!skip_entry(&cur, &total, 0)) return 0;
  }
  for (unsigned i = 0; i < phrases; i++) {
    if (!skip_entry(&cur, &total, 1)) return 0;
  }
  return total;
}

typedef struct {
  char first[96];
  int index;
  int length;
} PhraseRef;

static int cmp_phrase_ref(const void *a, const void *b) {
  const PhraseRef *pa = (const PhraseRef *)a;
  const PhraseRef *pb = (const PhraseRef *)b;
  int c = strcmp(pa->first, pb->first);
  if (c) return c;
  if (pa->length < pb->length) return 1;
  if (pa->length > pb->length) return -1;
  return pa->index - pb->index;
}

static int cmp_bucket(const void *a, const void *b) {
  return strcmp(((const PhraseBucket *)a)->first, ((const PhraseBucket *)b)->first);
}

static void first_word_lower(const char *phrase, char *out, int cap) {
  char low[256];
  lexicon_lower(phrase, low, sizeof(low));
  const char *space = strchr(low, ' ');
  size_t n = space ? (size_t)(space - low) : strlen(low);
  if (n >= (size_t)cap) n = (size_t)cap - 1;
  memcpy(out, low, n);
  out[n] = '\0';
}

static void build_phrase_buckets(Lexicon *lex) {
  if (lex->phrase_count <= 0) return;
  PhraseRef *refs = (PhraseRef *)malloc(sizeof(PhraseRef) * (size_t)lex->phrase_count);
  if (!refs) return;
  for (int i = 0; i < lex->phrase_count; i++) {
    first_word_lower(lex->phrases[i].key, refs[i].first, sizeof(refs[i].first));
    refs[i].index = i;
    refs[i].length = (int)strlen(lex->phrases[i].key);
  }
  qsort(refs, (size_t)lex->phrase_count, sizeof(PhraseRef), cmp_phrase_ref);

  lex->buckets = (PhraseBucket *)calloc((size_t)lex->phrase_count, sizeof(PhraseBucket));
  if (!lex->buckets) {
    free(refs);
    return;
  }
  int i = 0;
  while (i < lex->phrase_count) {
    int j = i + 1;
    while (j < lex->phrase_count && strcmp(refs[j].first, refs[i].first) == 0) j++;
    PhraseBucket *bucket = &lex->buckets[lex->bucket_count++];
    bucket->first = arena_dup(lex, refs[i].first, strlen(refs[i].first));
    bucket->count = j - i;
    bucket->index = (int *)malloc(sizeof(int) * (size_t)bucket->count);
    if (bucket->index) {
      for (int k = 0; k < bucket->count; k++) bucket->index[k] = refs[i + k].index;
    } else {
      bucket->count = 0;
    }
    i = j;
  }
  qsort(lex->buckets, (size_t)lex->bucket_count, sizeof(PhraseBucket), cmp_bucket);
  free(refs);
}

int lexicon_load_mem(Lexicon *lex, const unsigned char *data, size_t size) {
  memset(lex, 0, sizeof(*lex));
  if (!data || size < 20) return 0;
  Cursor cur = { data, data + size };
  if (memcmp(cur.p, "BRLX", 4) != 0) return 0;
  cur.p += 4;
  unsigned version = 0, words = 0, forms = 0, phrases = 0;
  if (!cur_u32(&cur, &version) || version != 1 ||
      !cur_u32(&cur, &words) || !cur_u32(&cur, &forms) || !cur_u32(&cur, &phrases)) {
    return 0;
  }
  size_t arena = measure_strings(data, size, words, forms, phrases);
  if (!arena) return 0;
  /* Phrase bucket keys are extra short strings. */
  arena += (size_t)phrases * 96 + 64;
  lex->arena = (char *)malloc(arena);
  lex->arena_cap = arena;
  lex->words = (LexEntry *)calloc(words ? words : 1, sizeof(LexEntry));
  lex->forms = (LexForm *)calloc(forms ? forms : 1, sizeof(LexForm));
  lex->phrases = (LexEntry *)calloc(phrases ? phrases : 1, sizeof(LexEntry));
  if (!lex->arena || !lex->words || !lex->forms || !lex->phrases) {
    lexicon_free(lex);
    return 0;
  }
  for (unsigned i = 0; i < words; i++) {
    unsigned zipf = 0;
    lex->words[i].key = cur_arena_str(lex, &cur);
    lex->words[i].gloss = cur_arena_str(lex, &cur);
    if (!lex->words[i].key || !lex->words[i].gloss || !cur_u16(&cur, &zipf)) {
      lexicon_free(lex);
      return 0;
    }
    lex->words[i].zipf = (short)zipf;
    lex->word_count++;
  }
  for (unsigned i = 0; i < forms; i++) {
    lex->forms[i].key = cur_arena_str(lex, &cur);
    lex->forms[i].lemma = cur_arena_str(lex, &cur);
    if (!lex->forms[i].key || !lex->forms[i].lemma) {
      lexicon_free(lex);
      return 0;
    }
    lex->form_count++;
  }
  for (unsigned i = 0; i < phrases; i++) {
    unsigned zipf = 0;
    lex->phrases[i].key = cur_arena_str(lex, &cur);
    lex->phrases[i].gloss = cur_arena_str(lex, &cur);
    if (!lex->phrases[i].key || !lex->phrases[i].gloss || !cur_u16(&cur, &zipf)) {
      lexicon_free(lex);
      return 0;
    }
    lex->phrases[i].zipf = (short)zipf;
    lex->phrase_count++;
  }
  qsort(lex->words, (size_t)lex->word_count, sizeof(LexEntry), cmp_entry);
  qsort(lex->forms, (size_t)lex->form_count, sizeof(LexForm), cmp_form);
  qsort(lex->phrases, (size_t)lex->phrase_count, sizeof(LexEntry), cmp_entry);
  build_phrase_buckets(lex);
  return 1;
}

int lexicon_load(Lexicon *lex, const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return 0;
  }
  long sz = ftell(f);
  if (sz <= 0 || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return 0;
  }
  unsigned char *buf = (unsigned char *)malloc((size_t)sz);
  if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
    free(buf);
    fclose(f);
    return 0;
  }
  fclose(f);
  int ok = lexicon_load_mem(lex, buf, (size_t)sz);
  free(buf);
  return ok;
}

void lexicon_free(Lexicon *lex) {
  if (!lex) return;
  free(lex->words);
  free(lex->forms);
  free(lex->phrases);
  for (int i = 0; i < lex->bucket_count; i++) free(lex->buckets[i].index);
  free(lex->buckets);
  free(lex->arena);
  memset(lex, 0, sizeof(*lex));
}

static const LexEntry *entry_for_lemma(const Lexicon *lex, const char *lemma) {
  const LexEntry *hit = find_entry(lex->words, lex->word_count, lemma);
  if (hit) return hit;
  char low[128];
  lexicon_lower(lemma, low, sizeof(low));
  return find_entry(lex->words, lex->word_count, low);
}

const LexEntry *lexicon_word(const Lexicon *lex, const char *key) {
  if (!lex || !key || !key[0]) return NULL;
  return find_entry(lex->words, lex->word_count, key);
}

const LexEntry *lexicon_lookup(const Lexicon *lex, const char *surface, char *lemma_out, int lemma_cap) {
  if (!lex || !surface || !surface[0]) return NULL;
  char low[128], titled[128];
  lexicon_lower(surface, low, sizeof(low));
  title_copy(surface, titled, sizeof(titled));
  const char *cands[3] = { surface, low, titled };
  for (int i = 0; i < 3; i++) {
    const char *key = cands[i];
    const LexEntry *phrase = find_entry(lex->phrases, lex->phrase_count, key);
    if (phrase) {
      if (lemma_out) snprintf(lemma_out, (size_t)lemma_cap, "%s", phrase->key);
      return phrase;
    }
    const LexEntry *direct = find_entry(lex->words, lex->word_count, key);
    const LexForm *form = find_form(lex->forms, lex->form_count, key);
    const LexForm *lower_form = find_form(lex->forms, lex->form_count, low);
    const char *lemma = form ? form->lemma : NULL;
    if (lemma && lower_form && strcmp(lemma, lower_form->lemma) != 0) {
      const LexEntry *rare = entry_for_lemma(lex, lemma);
      const LexEntry *common = entry_for_lemma(lex, lower_form->lemma);
      if ((common ? common->zipf : 0) > (rare ? rare->zipf : 0) + 100) lemma = lower_form->lemma;
    }
    const LexEntry *formed = lemma ? entry_for_lemma(lex, lemma) : NULL;
    int alias = direct && lemma && key[0] >= 'a' && key[0] <= 'z' &&
                !(lemma[0] >= 'a' && lemma[0] <= 'z');
    if (formed && !alias && !strchr(lemma, ' ') &&
        (!direct || formed->zipf >= direct->zipf)) {
      if (lemma_out) snprintf(lemma_out, (size_t)lemma_cap, "%s", lemma);
      return formed;
    }
    if (direct) {
      if (lemma_out) snprintf(lemma_out, (size_t)lemma_cap, "%s", direct->key);
      return direct;
    }
  }
  return NULL;
}

typedef struct {
  char *key;
  unsigned char rank;
} LevelTag;

static LevelTag *g_levels;
static int g_level_count;
static char *g_level_arena;

static int level_rank_of(const char *level) {
  if (level && strcmp(level, "B2") == 0) return 4;
  if (level && strcmp(level, "C1") == 0) return 5;
  if (level && strcmp(level, "C2") == 0) return 6;
  return 3;
}

static int cefr_rank_of(const char *tag) {
  if (!tag) return 0;
  if (strcmp(tag, "A1") == 0) return 1;
  if (strcmp(tag, "A2") == 0) return 2;
  if (strcmp(tag, "B1") == 0) return 3;
  if (strcmp(tag, "B2") == 0) return 4;
  if (strcmp(tag, "C1") == 0) return 5;
  if (strcmp(tag, "C2") == 0) return 6;
  return 0;
}

static int cmp_level_tag(const void *a, const void *b) {
  return strcmp(((const LevelTag *)a)->key, ((const LevelTag *)b)->key);
}

void lexicon_free_levels(void) {
  free(g_levels);
  free(g_level_arena);
  g_levels = NULL;
  g_level_arena = NULL;
  g_level_count = 0;
}

int lexicon_load_levels_mem(const char *text, size_t size) {
  lexicon_free_levels();
  if (!text || size == 0) return 0;
  int cap = 1;
  for (size_t i = 0; i < size; i++) if (text[i] == '\n') cap++;
  size_t arena_cap = size + 8;
  g_level_arena = (char *)malloc(arena_cap);
  g_levels = (LevelTag *)calloc((size_t)cap, sizeof(LevelTag));
  if (!g_level_arena || !g_levels) {
    lexicon_free_levels();
    return 0;
  }
  size_t used = 0;
  size_t pos = 0;
  while (pos < size && g_level_count < cap) {
    size_t start = pos;
    while (pos < size && text[pos] != '\n') pos++;
    size_t len = pos - start;
    if (pos < size) pos++;
    if (len == 0 || text[start] == '#') continue;
    char line[160];
    if (len >= sizeof(line)) len = sizeof(line) - 1;
    memcpy(line, text + start, len);
    line[len] = '\0';
    if (line[len - 1] == '\r') line[--len] = '\0';
    char *tab = strchr(line, '\t');
    if (!tab) continue;
    *tab = '\0';
    int rank = cefr_rank_of(tab + 1);
    if (!rank || !line[0]) continue;
    size_t n = strlen(line) + 1;
    if (used + n > arena_cap) break;
    memcpy(g_level_arena + used, line, n);
    g_levels[g_level_count].key = g_level_arena + used;
    g_levels[g_level_count].rank = (unsigned char)rank;
    g_level_count++;
    used += n;
  }
  qsort(g_levels, (size_t)g_level_count, sizeof(LevelTag), cmp_level_tag);
  return g_level_count > 0;
}

int lexicon_load_levels(const char *path) {
  lexicon_free_levels();
  if (!path) return 0;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return 0;
  }
  long sz = ftell(f);
  if (sz <= 0 || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return 0;
  }
  char *buf = (char *)malloc((size_t)sz + 1);
  if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
    free(buf);
    fclose(f);
    return 0;
  }
  fclose(f);
  buf[sz] = '\0';
  int ok = lexicon_load_levels_mem(buf, (size_t)sz);
  free(buf);
  return ok;
}

int lexicon_level_rank(const char *key) {
  if (!key || !g_levels || g_level_count <= 0) return 0;
  char low[128];
  lexicon_lower(key, low, sizeof(low));
  int lo = 0, hi = g_level_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int cmp = strcmp(low, g_levels[mid].key);
    if (cmp == 0) return g_levels[mid].rank;
    if (cmp < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return 0;
}

static int key_len(const char *key) {
  int n = 0;
  for (const unsigned char *p = (const unsigned char *)(key ? key : ""); *p; p++) {
    if (*p != ' ') n++;
  }
  return n;
}

int lexicon_fits_level_lang(const char *lang, const char *key, short zipf, const char *level) {
  int want = level_rank_of(level);
  int tag = lexicon_level_rank(key);
  int z = zipf;
  int german = lang && strcmp(lang, "de") == 0;
  int cap = german ? 420 : 480;
  if (want == 4) cap = german ? 400 : 450;
  else if (want == 5) cap = german ? 370 : 400;
  else if (want >= 6) cap = german ? 345 : 340;
  /* A high tag does not keep a still-common word inside an advanced level. */
  if (z >= cap) return 0;
  if (tag > 0) return tag >= want && tag <= want + 1;
  if (key && strchr(key, ' ') && want >= 5 && z >= (german ? 320 : 330)) return 0;
  if (z <= 0) return want >= 5 && key_len(key) >= 6;
  /* German and English do not share the same frequency scale. */
  if (german) {
    if (want <= 3) return z >= 330 && z < 420;
    if (want == 4) return z >= 300 && z < 385;
    if (want == 5) return z >= 250 && z < 340;
    return z >= 170 && z < 300;
  }
  if (want <= 3) return z >= 355 && z < 475;
  if (want == 4) return z >= 315 && z < 425;
  if (want == 5) return z >= 250 && z < 340;
  return z >= 170 && z < 305;
}

int lexicon_fits_level(const char *key, short zipf, const char *level) {
  return lexicon_fits_level_lang("en", key, zipf, level);
}

int lexicon_is_hard(const LexEntry *entry, const char *level) {
  if (!entry || !entry->gloss || !entry->gloss[0]) return 0;
  return lexicon_fits_level(entry->key, entry->zipf, level);
}

static int token_is_word(const char *token) {
  if (!token || !token[0]) return 0;
  for (const unsigned char *p = (const unsigned char *)token; *p; p++) {
    if (*p < 0x80 && !((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '\'')) return 0;
  }
  return 1;
}

static int phrase_matches(const Lexicon *lex, const char *phrase, char **tokens, int index, int length) {
  char surface[256];
  surface[0] = '\0';
  for (int i = 0; i < length; i++) {
    if (i) strncat(surface, " ", sizeof(surface) - strlen(surface) - 1);
    char low[96];
    lexicon_lower(tokens[index + i], low, sizeof(low));
    strncat(surface, low, sizeof(surface) - strlen(surface) - 1);
  }
  char wanted[256];
  lexicon_lower(phrase, wanted, sizeof(wanted));
  if (strcmp(surface, wanted) == 0) return 1;
  /* Allow an inflected first word, e.g. came → come. */
  char first[96], wanted_first[96];
  lexicon_lower(tokens[index], first, sizeof(first));
  {
    const char *space = strchr(wanted, ' ');
    size_t n = space ? (size_t)(space - wanted) : strlen(wanted);
    if (n >= sizeof(wanted_first)) n = sizeof(wanted_first) - 1;
    memcpy(wanted_first, wanted, n);
    wanted_first[n] = '\0';
  }
  if (strcmp(first, wanted_first) != 0) {
    char lemma[128];
    const LexForm *form = find_form(lex->forms, lex->form_count, tokens[index]);
    if (!form) form = find_form(lex->forms, lex->form_count, first);
    if (!form) return 0;
    lexicon_lower(form->lemma, lemma, sizeof(lemma));
    if (strcmp(lemma, wanted_first) != 0) return 0;
    char rebuilt[256];
    snprintf(rebuilt, sizeof(rebuilt), "%s%s", wanted_first, surface + strlen(first));
    snprintf(surface, sizeof(surface), "%s", rebuilt);
    if (strcmp(surface, wanted) == 0) return 1;
  }
  const char *slot = strstr(wanted, "someone's");
  if (!slot) slot = strstr(wanted, "somebody's");
  if (!slot) return 0;
  char prefix[128], suffix[128];
  size_t pre = (size_t)(slot - wanted);
  if (pre >= sizeof(prefix)) return 0;
  memcpy(prefix, wanted, pre);
  prefix[pre] = '\0';
  const char *rest = slot + (strncmp(slot, "someone's", 9) == 0 ? 9 : 10);
  snprintf(suffix, sizeof(suffix), "%s", rest);
  if (strncmp(surface, prefix, pre) != 0) return 0;
  const char *mid = surface + pre;
  const char *options[] = { "the", "a", "an", "his", "her", "my", "their", "our" };
  for (int i = 0; i < 8; i++) {
    size_t n = strlen(options[i]);
    if (strncmp(mid, options[i], n) == 0 && strcmp(mid + n, suffix) == 0) return 1;
  }
  return 0;
}

static int find_bucket(const Lexicon *lex, const char *first) {
  int lo = 0, hi = lex->bucket_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(lex->buckets[mid].first, first);
    if (c == 0) return mid;
    if (c < 0) lo = mid + 1;
    else hi = mid - 1;
  }
  return -1;
}

static const LexEntry *phrase_in_bucket(const Lexicon *lex, int found, char **tokens, int count, int index, int *length_out) {
  if (found < 0) return NULL;
  for (int n = 0; n < lex->buckets[found].count; n++) {
    const LexEntry *phrase = &lex->phrases[lex->buckets[found].index[n]];
    int length = 1;
    for (const char *p = phrase->key; *p; p++) if (*p == ' ') length++;
    if (index + length > count) continue;
    int words_ok = 1;
    for (int i = 0; i < length; i++) {
      if (!token_is_word(tokens[index + i])) words_ok = 0;
    }
    if (!words_ok) continue;
    if (phrase_matches(lex, phrase->key, tokens, index, length)) {
      if (length_out) *length_out = length;
      return phrase;
    }
  }
  return NULL;
}

const LexEntry *lexicon_phrase_at(const Lexicon *lex, char **tokens, int count, int index, int *length_out) {
  if (!lex || index < 0 || index >= count || !token_is_word(tokens[index])) return NULL;
  char first[96];
  lexicon_lower(tokens[index], first, sizeof(first));
  const LexEntry *hit = phrase_in_bucket(lex, find_bucket(lex, first), tokens, count, index, length_out);
  if (hit) return hit;
  const LexForm *form = find_form(lex->forms, lex->form_count, tokens[index]);
  if (!form) form = find_form(lex->forms, lex->form_count, first);
  if (!form || strchr(form->lemma, ' ')) return NULL;
  char lemma[96];
  lexicon_lower(form->lemma, lemma, sizeof(lemma));
  if (strcmp(lemma, first) == 0) return NULL;
  return phrase_in_bucket(lex, find_bucket(lex, lemma), tokens, count, index, length_out);
}
