#ifndef FOLIOVERB_GLOSS_H
#define FOLIOVERB_GLOSS_H

enum {
  POS_ANY = 0,
  POS_NOUN,
  POS_VERB,
  POS_ADJ
};

int sense_bad(const char *sense, int n);
int gloss_usable(const char *gloss);
int gloss_base_lemma(const char *gloss, char *out, int cap);
int gloss_has_pos(const char *gloss, int want);
int german_capital(const char *token);
int guess_pos(const char *lang, const char *gloss, const char *lemma, char **tokens, int count, int index);
void study_gloss(const char *lemma, const char *gloss, char *out, int cap, int want);

#endif
