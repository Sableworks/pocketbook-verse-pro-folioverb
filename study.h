#ifndef BOOK_VOCAB_STUDY_H
#define BOOK_VOCAB_STUDY_H

#include "analyze.h"
#include "profile.h"

enum {
  EX_MEANING = 0,
  EX_REVERSE,
  EX_CLOZE,
  EX_PHRASE,
  EX_CONTEXT,
  EX_MATCH,
  EX_ORDER,
  EX_GRID,
  EX_SEQUENCE,
  EX_RHYTHM,
  EX_COUNT
};

typedef struct {
  int kind;
  int item_index;
  int item_ids[4];
  int pair_count;
  char prompt[360];
  char hint[280];
  char choice[4][96];
  int correct;
  char left[4][80];
  char right[4][96];
  int right_of[4];
  int token_count;
  char token[6][40];
  int token_order[6];
} Exercise;

typedef struct {
  int weight[EX_COUNT];
} PrefMix;

void pref_default(PrefMix *mix);
void pref_from_profile(PrefMix *mix, const LearnerProfile *profile);
int study_syllables(const char *word);
int study_make_exercise(const StudyPack *pack, int item_index, const PrefMix *mix, unsigned seed, Exercise *out);
int study_make_kind(const StudyPack *pack, int item_index, int kind, unsigned seed, Exercise *out);
int study_make_match(const StudyPack *pack, const int *ids, int n, unsigned seed, Exercise *out);
int study_make_grid(const StudyPack *pack, const int *ids, int n, unsigned seed, Exercise *out);
int study_make_sequence(const StudyPack *pack, const int *ids, int n, unsigned seed, Exercise *out);
int study_batch_ids(const StudyPack *pack, int batch, int *ids, int cap);
int study_next_in_batch(const StudyPack *pack, int batch, int after_slot);
int study_item_at_batch(const StudyPack *pack, int batch, int slot);
int study_retry_slot(const StudyPack *pack, int batch, int after_slot);
void study_clear_retry(StudyPack *pack, int batch);
int study_save(const StudyPack *pack, const char *path);
int study_load(StudyPack *pack, const char *path);

#endif
