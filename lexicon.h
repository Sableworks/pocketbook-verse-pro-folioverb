#ifndef BESIDE_LEXICON_H
#define BESIDE_LEXICON_H

#include <stddef.h>

typedef struct {
  char *key;
  char *gloss;
  short zipf; /* zipf * 100 */
} LexEntry;

typedef struct {
  char *key;
  char *lemma;
} LexForm;

typedef struct {
  char *first;
  int *index;
  int count;
} PhraseBucket;

typedef struct {
  LexEntry *words;
  int word_count;
  LexForm *forms;
  int form_count;
  LexEntry *phrases;
  int phrase_count;
  PhraseBucket *buckets;
  int bucket_count;
  char *arena;
  size_t arena_cap;
  size_t arena_used;
} Lexicon;

int lexicon_load(Lexicon *lex, const char *path);
int lexicon_load_mem(Lexicon *lex, const unsigned char *data, size_t size);
void lexicon_free(Lexicon *lex);
const LexEntry *lexicon_lookup(const Lexicon *lex, const char *surface, char *lemma_out, int lemma_cap);
const LexEntry *lexicon_word(const Lexicon *lex, const char *key);
int lexicon_load_levels(const char *path);
int lexicon_load_levels_mem(const char *text, size_t size);
void lexicon_free_levels(void);
int lexicon_level_rank(const char *key);
int lexicon_is_hard(const LexEntry *entry, const char *level);
int lexicon_fits_level(const char *key, short zipf, const char *level);
int lexicon_fits_level_lang(const char *lang, const char *key, short zipf, const char *level);
const LexEntry *lexicon_phrase_at(const Lexicon *lex, char **tokens, int count, int index, int *length_out);
void lexicon_lower(const char *src, char *dst, int cap);

#endif
