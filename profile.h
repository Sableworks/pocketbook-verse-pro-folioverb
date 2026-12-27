#ifndef FOLIOVERB_PROFILE_H
#define FOLIOVERB_PROFILE_H

enum {
  MI_LING = 0,
  MI_LOGIC,
  MI_SPATIAL,
  MI_MUSIC,
  MI_BODY,
  MI_INTER,
  MI_INTRA,
  MI_NAT,
  MI_COUNT
};

typedef struct {
  int score[MI_COUNT];
  int primary;
  int secondary;
  int done;
} LearnerProfile;

void profile_reset(LearnerProfile *p);
void profile_add(LearnerProfile *p, int type, int points);
void profile_finish(LearnerProfile *p);
int profile_question_count(void);
const char *profile_intro(void);
const char *profile_question(int q);
const char *profile_choice(int q, int c);
void profile_apply_choice(LearnerProfile *p, int q, int c);
const char *profile_name(int type);
const char *profile_blurb(int type);
const char *profile_learn(int type);
const char *profile_tips(int type);
const char *profile_exercises(int type);
const char *profile_disclaimer(void);

#endif
