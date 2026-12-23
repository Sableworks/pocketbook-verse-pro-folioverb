#ifndef BOOK_VOCAB_STUDY_H
#define BOOK_VOCAB_STUDY_H

#include "analyze.h"

enum {
  EX_MEANING = 0,
  EX_CLOZE = 1,
  EX_PHRASE = 2,
  EX_REVERSE = 3
};

typedef struct {
  int kind;
  int item_index;
  char prompt[360];
  char hint[280];
  char choice[4][96];
  int correct;
} Exercise;

typedef struct {
  int meaning;
  int cloze;
  int phrase;
  int reverse;
} PrefMix;

void pref_default(PrefMix *mix);
int study_make_exercise(const StudyPack *pack, int item_index, const PrefMix *mix, unsigned seed, Exercise *out);
int study_next_in_batch(const StudyPack *pack, int batch, int after_slot);
int study_item_at_batch(const StudyPack *pack, int batch, int slot);
int study_retry_slot(const StudyPack *pack, int batch, int after_slot);
void study_clear_retry(StudyPack *pack, int batch);
int study_save(const StudyPack *pack, const char *path);
int study_load(StudyPack *pack, const char *path);

#endif
