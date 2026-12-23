#ifndef BOOK_VOCAB_ANALYZE_H
#define BOOK_VOCAB_ANALYZE_H

#include "lexicon.h"

typedef struct {
  char *text;
  int hard;
  int gloss;
  char *lemma;
  char *meaning;
  short zipf;
} Piece;

typedef struct {
  int heading;
  Piece *pieces;
  int count;
} Block;

typedef struct {
  char *title;
  Block *blocks;
  int count;
} Chapter;

typedef struct {
  char *title;
  Chapter *chapters;
  int count;
} Book;

typedef struct {
  char lemma[80];
  char gloss[96];
  char surface[80];
  char sentence[280];
  short zipf;
  int count;
  int phrase;
  int known;
  int wrong;
  int right;
  int retry;
  int score;
} StudyItem;

typedef struct {
  StudyItem *items;
  int count;
  int cap;
  int found;
  int full_set;
} StudyPack;

void book_free(Book *book);
void study_pack_free(StudyPack *pack);
int study_build(const Book *book, const Lexicon *lex, const char *lang, const char *level, StudyPack *pack);
int study_apply_set(StudyPack *pack, int full_set);
int study_active_count(const StudyPack *pack);
int study_batch_count(const StudyPack *pack);
int study_batch_size(void);

#endif
