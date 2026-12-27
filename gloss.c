#include "gloss.h"
#include "lexicon.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

static int sense_has(const char *sense, int n, const char *needle) {
  int m = (int)strlen(needle);
  if (m <= 0 || n < m) return 0;
  for (int i = 0; i <= n - m; i++) {
    if (strncasecmp(sense + i, needle, (size_t)m) == 0) return 1;
  }
  return 0;
}

static int name_gloss(const char *gloss) {
  if (!gloss) return 0;
  if (strncasecmp(gloss, "nazwa", 5) == 0) return 1;
  if (strncasecmp(gloss, "imię", 5) == 0 || strncasecmp(gloss, "imie", 4) == 0) return 1;
  if (strncasecmp(gloss, "nazwisko", 8) == 0) return 1;
  return strstr(gloss, "imię") != NULL;
}

int sense_bad(const char *sense, int n) {
  if (n <= 0) return 1;
  if (n == 3 && strncasecmp(sense, "zob", 3) == 0) return 1;
  if (n >= 4 && strncasecmp(sense, "präd", 4) == 0) return 1;
  if (n >= 5 && strncasecmp(sense, "lm od", 5) == 0) return 1;
  if (sense_has(sense, n, "stopień wyższy")) return 1;
  if (sense_has(sense, n, "czas przeszły")) return 1;
  if (sense_has(sense, n, "imiesłów")) return 1;
  if (sense_has(sense, n, "czasownika")) return 1;
  if (sense_has(sense, n, "Straße:")) return 1;
  if (strncasecmp(sense, "Mil", 3) == 0 && (n == 3 || sense[3] == '.' || sense[3] == ' ')) return 1;
  if (sense_has(sense, n, "homoseksual")) return 1;
  if (n <= 3 && (unsigned char)sense[0] == 0xE2) return 1;
  return 0;
}

int german_capital(const char *token) {
  const unsigned char *p = (const unsigned char *)(token ? token : "");
  if (*p >= 'A' && *p <= 'Z') return 1;
  if (p[0] == 0xC3 && p[1] >= 0x80 && p[1] <= 0x9E && p[1] != 0x97) return 1;
  return 0;
}

int gloss_usable(const char *gloss) {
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
  if (strcasecmp(gloss, "zob") == 0 || strcasecmp(gloss, "zob.") == 0) return 0;
  if (strncasecmp(gloss, "lm od", 5) == 0 || strstr(gloss, "lm od:")) return 0;
  if (sense_bad(gloss, (int)strlen(gloss)) && !strchr(gloss, ';')) return 0;
  if (strlen(gloss) < 3) return 0;
  return 1;
}

int gloss_base_lemma(const char *gloss, char *out, int cap) {
  const char *p = NULL;
  if (!gloss || !out || cap < 3) return 0;
  if ((p = strstr(gloss, "lm od ")) != NULL) p += 6;
  else if ((p = strstr(gloss, "stopień wyższy od ")) != NULL) p += (int)strlen("stopień wyższy od ");
  else if ((p = strstr(gloss, "czasownika ")) != NULL) p += (int)strlen("czasownika ");
  else return 0;
  while (*p == ' ') p++;
  int n = 0;
  while (p[n] && p[n] != ' ' && p[n] != ';' && p[n] != ',' && p[n] != '.' && n < cap - 1) n++;
  if (n < 2) return 0;
  memcpy(out, p, (size_t)n);
  out[n] = '\0';
  return 1;
}

static int polish_infinitive(const char *sense, int n) {
  int i = 0;
  if (!sense || n < 4) return 0;
  while (i < n && sense[i] != ' ' && sense[i] != ',') i++;
  if (i < 4) return 0;
  if (i >= 3 && strncmp(sense + i - 3, "ać", 3) == 0) return 1;
  if (i >= 3 && strncmp(sense + i - 3, "ić", 3) == 0) return 1;
  if (i >= 3 && strncmp(sense + i - 3, "yć", 3) == 0) return 1;
  if (i >= 4 && strncmp(sense + i - 4, "eć", 4) == 0) return 1;
  return 0;
}

static int polish_adjective(const char *sense, int n) {
  int i = 0;
  if (!sense || n < 3 || polish_infinitive(sense, n)) return 0;
  while (i < n && sense[i] != ' ' && sense[i] != ',') i++;
  if (i < 3) return 0;
  if (sense[i - 1] == 'y' || sense[i - 1] == 'i') return 1;
  return 0;
}

static int sense_pos_of(const char *sense, int n) {
  if (n >= 6 && strncasecmp(sense, "czas. ", 6) == 0) return POS_VERB;
  if (n >= 7 && strncasecmp(sense, "przym. ", 7) == 0) return POS_ADJ;
  if (n >= 7 && strncasecmp(sense, "rzecz. ", 7) == 0) return POS_NOUN;
  if (polish_infinitive(sense, n)) return POS_VERB;
  if (polish_adjective(sense, n)) return POS_ADJ;
  return POS_NOUN;
}

static void strip_pos_prefix(const char *sense, int n, const char **text, int *len) {
  *text = sense;
  *len = n;
  if (n >= 6 && strncasecmp(sense, "czas. ", 6) == 0) {
    *text = sense + 6;
    *len = n - 6;
  } else if (n >= 7 && (strncasecmp(sense, "przym. ", 7) == 0 || strncasecmp(sense, "rzecz. ", 7) == 0)) {
    *text = sense + 7;
    *len = n - 7;
  }
  while (*len > 0 && **text == ' ') {
    (*text)++;
    (*len)--;
  }
}

static int word_token(const char *token) {
  unsigned char c;
  if (!token || !token[0]) return 0;
  c = (unsigned char)token[0];
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80;
}

static int english_cue(const char *token, const char **words, int count) {
  char low[48];
  int n = 0;
  if (!token) return 0;
  while (token[n] && n < (int)sizeof(low) - 1) {
    unsigned char c = (unsigned char)token[n];
    low[n] = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    n++;
  }
  low[n] = '\0';
  for (int i = 0; i < count; i++) if (strcmp(low, words[i]) == 0) return 1;
  return 0;
}

int gloss_has_pos(const char *gloss, int want) {
  const char *p = gloss ? gloss : "";
  while (*p) {
    while (*p == ' ' || *p == ';') p++;
    if (!*p) break;
    const char *start = p;
    while (*p && *p != ';') p++;
    int n = (int)(p - start);
    while (n > 0 && start[n - 1] == ' ') n--;
    if (n > 0 && sense_pos_of(start, n) == want) return 1;
  }
  return 0;
}

static int function_word(const char *token) {
  static const char *words[] = {
    "a", "an", "the", "and", "or", "but", "if", "as", "than", "then", "to", "of", "in", "on", "at",
    "by", "for", "with", "from", "into", "onto", "over", "under", "after", "before", "beside",
    "about", "through", "against", "without", "within", "he", "she", "it", "they", "we", "you",
    "i", "his", "her", "their", "this", "that", "these", "those", "too", "very", "so", "not"
  };
  return english_cue(token, words, (int)(sizeof(words) / sizeof(words[0])));
}

static int content_next(const char *token) {
  return word_token(token) && !function_word(token);
}

int guess_pos(const char *lang, const char *gloss, const char *lemma, char **tokens, int count, int index) {
  static const char *adj_prev[] = {
    "looked", "look", "looks", "felt", "feel", "feels", "seemed", "seem", "seems",
    "became", "become", "too", "very", "so", "quite"
  };
  static const char *verb_prev[] = { "was", "were", "is", "are", "be", "been", "to", "did", "do", "does" };
  static const char *aux_to[] = { "to", "did", "do", "does" };
  static const char *copula[] = { "was", "were", "is", "are", "be", "been" };
  const char *surface = tokens[index];
  const char *prev = index > 0 ? tokens[index - 1] : "";
  const char *next = index + 1 < count ? tokens[index + 1] : "";
  int len = (int)strlen(surface);
  char low[96];
  if (strcmp(lang, "de") == 0) {
    if (surface[0] >= 'A' && surface[0] <= 'Z') return POS_NOUN;
    if ((unsigned char)surface[0] >= 0xC3) return POS_NOUN;
    if (word_token(next) && ((next[0] >= 'A' && next[0] <= 'Z') || (unsigned char)next[0] >= 0xC3)) return POS_ADJ;
    if (len > 4 && (strcmp(surface + len - 1, "t") == 0 || strcmp(surface + len - 2, "en") == 0)) return POS_VERB;
    return POS_ANY;
  }
  lexicon_lower(surface, low, sizeof(low));
  if (len > 3 && strcmp(low + len - 3, "ing") == 0 &&
      english_cue(prev, verb_prev, (int)(sizeof(verb_prev) / sizeof(verb_prev[0])))) return POS_VERB;
  if (english_cue(prev, aux_to, 4)) return POS_VERB;
  if (english_cue(prev, adj_prev, (int)(sizeof(adj_prev) / sizeof(adj_prev[0])))) return POS_ADJ;
  if (english_cue(prev, copula, 6)) {
    if (len > 3 && (strcmp(low + len - 2, "ed") == 0 || strcmp(low + len - 3, "ing") == 0)) return POS_VERB;
    if (lemma && strcasecmp(low, lemma) != 0) return POS_VERB;
    return POS_ADJ;
  }
  if (content_next(next) && gloss_has_pos(gloss, POS_ADJ) && !(surface[0] >= 'A' && surface[0] <= 'Z')) return POS_ADJ;
  if (len > 3 && (strcmp(low + len - 2, "ed") == 0 || strcmp(low + len - 3, "ing") == 0)) {
    return content_next(next) ? POS_ADJ : POS_VERB;
  }
  if (lemma && strcasecmp(low, lemma) != 0) return content_next(next) && gloss_has_pos(gloss, POS_ADJ) ? POS_ADJ : POS_VERB;
  return POS_NOUN;
}

static void append_sense(char *out, int cap, const char *sense, int n) {
  if (n <= 0) return;
  if (out[0]) strncat(out, "; ", (size_t)cap - strlen(out) - 1);
  size_t used = strlen(out);
  if (used + (size_t)n >= (size_t)cap) n = cap - (int)used - 1;
  if (n > 0) {
    memcpy(out + used, sense, (size_t)n);
    out[used + (size_t)n] = '\0';
  }
}

void study_gloss(const char *lemma, const char *gloss, char *out, int cap, int want) {
  out[0] = '\0';
  if (!gloss) return;
  const char *p = gloss;
  int matched = 0;
  int fallback_ready = 0;
  char fallback[96];
  fallback[0] = '\0';
  while (*p) {
    while (*p == ' ' || *p == ';') p++;
    if (!*p) break;
    const char *start = p;
    while (*p && *p != ';') p++;
    int n = (int)(p - start);
    while (n > 0 && start[n - 1] == ' ') n--;
    if (n <= 0) continue;
    const char *text = start;
    int text_n = n;
    strip_pos_prefix(start, n, &text, &text_n);
    if (text_n <= 0) continue;
    if (lemma && strncasecmp(text, lemma, (size_t)text_n) == 0 && lemma[text_n] == '\0') continue;
    if (sense_bad(text, text_n)) continue;
    int pos = sense_pos_of(start, n);
    if (!fallback_ready) {
      append_sense(fallback, (int)sizeof(fallback), text, text_n);
      if (pos != POS_VERB) fallback_ready = 1;
    }
    if (want != POS_ANY && pos != want) continue;
    if (want == POS_ANY && out[0] && pos == POS_VERB && sense_pos_of(out, (int)strlen(out)) != POS_VERB) continue;
    append_sense(out, cap, text, text_n);
    matched++;
    if (matched >= 2 || (int)strlen(out) > 70) break;
  }
  if (!out[0] && fallback[0]) snprintf(out, (size_t)cap, "%s", fallback);
}
