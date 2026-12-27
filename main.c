#include "inkview.h"
#include "analyze.h"
#include "epub.h"
#include "lexicon.h"
#include "profile.h"
#include "sable_mark.h"
#include "sample_books.h"
#include "study.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#ifndef KEY_HOME
#define KEY_HOME 0x1a
#endif

#define APP_NAME "Folioverb"
#define APP_SUBTITLE "Słownictwo z książki"
#define COL_SPLASH 0xE7DFD0
#define SPLASH_TIMER "folioverb_splash"
#define SPLASH_BRAND_MS 1400
#define SPLASH_APP_MS 1600
#define TOP_H 72
#define FOOT_H 88
#define MARGIN 18
#define SAFE_TOP 56
#define CACHE_DIR "/mnt/ext1/system/folioverb"
#define PREFS_PATH "/mnt/ext1/system/folioverb.ini"

enum {
  SCR_SPLASH = 0,
  SCR_START,
  SCR_PREF,
  SCR_HOME,
  SCR_LIBRARY,
  SCR_AMOUNT,
  SCR_KNOWN,
  SCR_PACKS,
  SCR_CARD,
  SCR_QUIZ,
  SCR_DONE,
  SCR_PROFILE
};

typedef struct {
  int kind; /* 0 parent, 1 dir, 2 epub, 3 sample */
  char label[256];
  char path[768];
} BrowseItem;

static struct {
  unsigned short width, height, depth, scanline;
  unsigned char data[SABLE_MARK_HEIGHT * SABLE_MARK_SCANLINE];
} sable_mark;

static struct {
  int sw, sh;
  int screen;
  int splash_phase;
  char lang[4];
  char level[4];
  char status[180];
  char data_dir[512];
  Lexicon lex;
  int lex_ready;
  char lex_lang[4];
  Book book;
  int book_ready;
  StudyPack pack;
  int pack_ready;
  char book_path[768];
  unsigned long long book_hash;
  PrefMix mix;
  LearnerProfile profile;
  int pref_step;
  int pref_done;
  int profile_page;
  int mini_phase;
  int mini_pick;
  int mini_ready;
  int mini_order[4];
  int seq_used[6];
  BrowseItem *items;
  int item_count;
  int item_scroll;
  char cwd[768];
  int known_page;
  int batch;
  int slot;
  int intro;
  int showing_card;
  Exercise exercise;
  Exercise queue[28];
  int queue_n;
  int queue_pos;
  int answered;
  int chosen;
  int last_ok;
  int retry_pass;
  int session_right;
  int session_wrong;
  int match_left;
  int match_done[4];
  int match_miss;
  int match_bad[4];
  int grid_ready;
  int seq_ready;
  int seq_next;
  int order_next;
  int order_used[6];
  char order_built[160];
  char order_expect[160];
  char last_book[768];
  ifont *font_ui;
  ifont *font_ui_b;
  ifont *font_small;
  ifont *font_credit;
} g;

static void draw_current(void);
static void splash_timer(void);

static void safe_copy(char *dst, size_t cap, const char *src) {
  if (!dst || cap == 0) return;
  snprintf(dst, cap, "%s", src ? src : "");
}

static int file_exists(const char *path) {
  struct stat st;
  if (iv_stat(path, &st) == 0) return 1;
  return stat(path, &st) == 0;
}

static void close_file(FILE *f, int iv) {
  if (!f) return;
  if (iv) iv_fclose(f);
  else fclose(f);
}

static unsigned char *read_all(const char *path, size_t *out_size) {
  if (out_size) *out_size = 0;
  FILE *f = iv_fopen(path, "rb");
  int iv = 1;
  if (!f) {
    f = fopen(path, "rb");
    iv = 0;
  }
  if (!f) return NULL;
  size_t sz = 0;
  struct stat st;
  if (iv_stat(path, &st) == 0 && st.st_size > 0) sz = (size_t)st.st_size;
  else if (stat(path, &st) == 0 && st.st_size > 0) sz = (size_t)st.st_size;
  if (sz == 0 || sz > 40 * 1024 * 1024) {
    close_file(f, iv);
    return NULL;
  }
  unsigned char *buf = (unsigned char *)malloc(sz);
  if (!buf) {
    close_file(f, iv);
    return NULL;
  }
  size_t got = 0;
  while (got < sz) {
    int n = iv ? iv_fread(buf + got, 1, (int)(sz - got), f) : (int)fread(buf + got, 1, sz - got, f);
    if (n <= 0) break;
    got += (size_t)n;
  }
  close_file(f, iv);
  if (got == 0) {
    free(buf);
    return NULL;
  }
  if (out_size) *out_size = got;
  return buf;
}

static unsigned long long fnv64(const unsigned char *data, size_t size) {
  unsigned long long hash = 1469598103934665603ULL;
  for (size_t i = 0; i < size; i++) {
    hash ^= data[i];
    hash *= 1099511628211ULL;
  }
  return hash;
}

static int ui_top(void) {
  int ph = PanelHeight();
  if (ph < SAFE_TOP) ph = SAFE_TOP;
  return ph;
}

static void draw_button(int x, int y, int w, int h, const char *label, int selected) {
  FillArea(x, y, w, h, selected ? BLACK : WHITE);
  DrawRect(x, y, w, h, BLACK);
  SetFont(g.font_ui, selected ? WHITE : BLACK);
  DrawTextRect(x + 8, y, w - 16, h, label, ALIGN_CENTER | VALIGN_MIDDLE);
}

static void draw_nav_button(int x, int y, int w, int h, const char *label, int enabled) {
  FillArea(x, y, w, h, WHITE);
  DrawRect(x, y, w, h, enabled ? BLACK : DGRAY);
  if (enabled) DrawRect(x + 1, y + 1, w - 2, h - 2, BLACK);
  SetFont(g.font_ui, enabled ? BLACK : DGRAY);
  DrawTextRect(x + 8, y, w - 16, h, label, ALIGN_CENTER | VALIGN_MIDDLE);
}

static int hit_button(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static void fit_label(char *label, int width) {
  int n;
  if (!label || !g.font_ui) return;
  SetFont(g.font_ui, BLACK);
  n = (int)strlen(label);
  while (n > 4 && StringWidth(label) > width) {
    n--;
    while (n > 0 && ((unsigned char)label[n] & 0xC0) == 0x80) n--;
    label[n] = '\0';
  }
  if (n > 3 && StringWidth(label) > width - 18) {
    while (n > 3 && ((unsigned char)label[n] & 0xC0) == 0x80) n--;
    if (n > 3) {
      label[n - 3] = '.';
      label[n - 2] = '.';
      label[n - 1] = '.';
      label[n] = '\0';
    }
  }
}

static void find_data_dir(void) {
  const char *candidates[] = {
    "/mnt/ext1/folioverb",
    "/mnt/ext1/applications/folioverb",
    "system/mnt/ext1/folioverb",
    "/work/system/mnt/ext1/folioverb",
    "folioverb",
    "data",
    "."
  };
  for (int i = 0; i < 7; i++) {
    char probe[640];
    snprintf(probe, sizeof(probe), "%s/en-pl.brl", candidates[i]);
    if (file_exists(probe)) {
      safe_copy(g.data_dir, sizeof(g.data_dir), candidates[i]);
      return;
    }
  }
  safe_copy(g.data_dir, sizeof(g.data_dir), "/mnt/ext1/folioverb");
}

static void save_prefs(void) {
  FILE *f = iv_fopen(PREFS_PATH, "w");
  int iv = 1;
  if (!f) {
    f = fopen(PREFS_PATH, "w");
    iv = 0;
  }
  if (!f) return;
  char buf[1200];
  int n = snprintf(buf, sizeof(buf),
                   "lang=%s\nlevel=%s\npref=%d\nprofile=%d\nprimary=%d\nsecondary=%d\n"
                   "s0=%d\ns1=%d\ns2=%d\ns3=%d\ns4=%d\ns5=%d\ns6=%d\ns7=%d\nbook=%s\n",
                   g.lang, g.level, g.pref_done, g.profile.done, g.profile.primary, g.profile.secondary,
                   g.profile.score[0], g.profile.score[1], g.profile.score[2], g.profile.score[3],
                   g.profile.score[4], g.profile.score[5], g.profile.score[6], g.profile.score[7],
                   g.last_book);
  if (n > 0) {
    if (iv) iv_fwrite(buf, 1, n, f);
    else fwrite(buf, 1, (size_t)n, f);
  }
  close_file(f, iv);
}

static void load_prefs(void) {
  pref_default(&g.mix);
  profile_reset(&g.profile);
  FILE *f = iv_fopen(PREFS_PATH, "r");
  int iv = 1;
  if (!f) {
    f = fopen(PREFS_PATH, "r");
    iv = 0;
  }
  if (!f) return;
  char line[800];
  while ((iv ? iv_fgets(line, sizeof(line), f) : fgets(line, sizeof(line), f)) != NULL) {
    if (strncmp(line, "lang=", 5) == 0) {
      safe_copy(g.lang, sizeof(g.lang), line + 5);
      g.lang[strcspn(g.lang, "\r\n")] = '\0';
    } else if (strncmp(line, "level=", 6) == 0) {
      safe_copy(g.level, sizeof(g.level), line + 6);
      g.level[strcspn(g.level, "\r\n")] = '\0';
    } else if (strncmp(line, "pref=", 5) == 0) g.pref_done = atoi(line + 5);
    else if (strncmp(line, "profile=", 8) == 0) g.profile.done = atoi(line + 8);
    else if (strncmp(line, "primary=", 8) == 0) g.profile.primary = atoi(line + 8);
    else if (strncmp(line, "secondary=", 10) == 0) g.profile.secondary = atoi(line + 10);
    else if (strncmp(line, "s0=", 3) == 0) g.profile.score[0] = atoi(line + 3);
    else if (strncmp(line, "s1=", 3) == 0) g.profile.score[1] = atoi(line + 3);
    else if (strncmp(line, "s2=", 3) == 0) g.profile.score[2] = atoi(line + 3);
    else if (strncmp(line, "s3=", 3) == 0) g.profile.score[3] = atoi(line + 3);
    else if (strncmp(line, "s4=", 3) == 0) g.profile.score[4] = atoi(line + 3);
    else if (strncmp(line, "s5=", 3) == 0) g.profile.score[5] = atoi(line + 3);
    else if (strncmp(line, "s6=", 3) == 0) g.profile.score[6] = atoi(line + 3);
    else if (strncmp(line, "s7=", 3) == 0) g.profile.score[7] = atoi(line + 3);
    else if (strncmp(line, "book=", 5) == 0) {
      safe_copy(g.last_book, sizeof(g.last_book), line + 5);
      g.last_book[strcspn(g.last_book, "\r\n")] = '\0';
    }
  }
  close_file(f, iv);
  if (g.profile.done) pref_from_profile(&g.mix, &g.profile);
  else pref_default(&g.mix);
}

static int ensure_lexicon(void) {
  if (g.lex_ready && strcmp(g.lex_lang, g.lang) == 0) return 1;
  if (g.lex_ready) {
    lexicon_free(&g.lex);
    g.lex_ready = 0;
  }
  char path[640];
  snprintf(path, sizeof(path), "%s/%s-pl.brl", g.data_dir, strcmp(g.lang, "de") == 0 ? "de" : "en");
  size_t sz = 0;
  unsigned char *buf = read_all(path, &sz);
  if (!buf) {
    safe_copy(g.status, sizeof(g.status), "Brak słownika. Skopiuj katalog folioverb.");
    return 0;
  }
  int ok = lexicon_load_mem(&g.lex, buf, sz);
  free(buf);
  if (!ok) {
    safe_copy(g.status, sizeof(g.status), "Nie udało się wczytać słownika.");
    return 0;
  }
  g.lex_ready = 1;
  safe_copy(g.lex_lang, sizeof(g.lex_lang), g.lang);
  lexicon_free_levels();
  {
    char levels[640];
    snprintf(levels, sizeof(levels), "%s/%s-cefr.tsv", g.data_dir, strcmp(g.lang, "de") == 0 ? "de" : "en");
    size_t level_sz = 0;
    unsigned char *level_buf = read_all(levels, &level_sz);
    if (level_buf) {
      lexicon_load_levels_mem((const char *)level_buf, level_sz);
      free(level_buf);
    }
  }
  return 1;
}

static void cache_path(char *out, int cap) {
  mkdir(CACHE_DIR, 0755);
  snprintf(out, (size_t)cap, "%s/%llx-%s-%s-v6.svp", CACHE_DIR, g.book_hash, g.lang, g.level);
}

static void persist_pack(void) {
  if (!g.pack_ready) return;
  char path[640];
  cache_path(path, sizeof(path));
  study_save(&g.pack, path);
}

static void init_splash_logos(void) {
  sable_mark.width = SABLE_MARK_W;
  sable_mark.height = SABLE_MARK_HEIGHT;
  sable_mark.depth = SABLE_MARK_DEPTH;
  sable_mark.scanline = SABLE_MARK_SCANLINE;
  memcpy(sable_mark.data, sable_mark_data, sizeof(sable_mark_data));
}

static void draw_splash(void) {
  ClearScreen();
  SetPanelType(0);
  FillArea(0, 0, g.sw, g.sh, COL_SPLASH);
  if (g.splash_phase == 0) {
    DrawBitmap((g.sw - sable_mark.width) / 2, (g.sh - sable_mark.height) / 2, (const ibitmap *)&sable_mark);
    if (g.font_credit) {
      SetFont(g.font_credit, DGRAY);
      const char *credit = "made by Mateusz Blumensztajn";
      DrawString((g.sw - StringWidth(credit)) / 2, g.sh - 56, credit);
    }
  } else {
    SetFont(g.font_ui_b, BLACK);
    DrawTextRect(MARGIN, g.sh / 2 - 56, g.sw - 2 * MARGIN, 56, APP_NAME, ALIGN_CENTER | VALIGN_MIDDLE);
    SetFont(g.font_ui, DGRAY);
    DrawTextRect(MARGIN, g.sh / 2 + 8, g.sw - 2 * MARGIN, 40, APP_SUBTITLE, ALIGN_CENTER | VALIGN_MIDDLE);
  }
  FullUpdate();
}

static void splash_finish(void) {
  if (g.screen != SCR_SPLASH) return;
  ClearTimer(splash_timer);
  SetPanelType(0);
  g.screen = (g.lang[0] && g.level[0]) ? (g.pref_done ? SCR_HOME : SCR_PREF) : SCR_START;
  draw_current();
}

static void splash_advance(void) {
  if (g.screen != SCR_SPLASH) return;
  if (g.splash_phase == 0) {
    g.splash_phase = 1;
    draw_splash();
    SetHardTimer(SPLASH_TIMER, splash_timer, SPLASH_APP_MS);
    return;
  }
  splash_finish();
}

static void splash_timer(void) { splash_advance(); }

static void free_items(void) {
  free(g.items);
  g.items = NULL;
  g.item_count = 0;
}

static void add_item(int kind, const char *label, const char *path) {
  BrowseItem *grown = (BrowseItem *)realloc(g.items, sizeof(BrowseItem) * (size_t)(g.item_count + 1));
  if (!grown) return;
  g.items = grown;
  BrowseItem *item = &g.items[g.item_count++];
  memset(item, 0, sizeof(*item));
  item->kind = kind;
  safe_copy(item->label, sizeof(item->label), label);
  safe_copy(item->path, sizeof(item->path), path);
}

static int ends_epub(const char *name) {
  size_t n = strlen(name);
  return n > 5 && strcasecmp(name + n - 5, ".epub") == 0;
}

static int cwd_is_root(void) {
  return strcmp(g.cwd, "/mnt/ext1") == 0 || strcmp(g.cwd, "/") == 0;
}

static void library_parent(void) {
  char *slash = strrchr(g.cwd, '/');
  if (!slash || slash == g.cwd) {
    safe_copy(g.cwd, sizeof(g.cwd), "/mnt/ext1");
    return;
  }
  *slash = '\0';
  if (g.cwd[0] == '\0') safe_copy(g.cwd, sizeof(g.cwd), "/mnt/ext1");
}

static void scan_library(void) {
  free_items();
  g.item_scroll = 0;
  if (!cwd_is_root()) add_item(0, "Wstecz", "");
  if (strcmp(g.lang, "de") == 0) add_item(3, "Przykład: Der gläserne Schlüssel", "sample:de");
  else add_item(3, "Przykład: The Glass Key", "sample:en");
  DIR *dir = opendir(g.cwd);
  if (!dir) return;
  struct dirent *ent;
  while ((ent = readdir(dir)) != NULL) {
    if (ent->d_name[0] == '.') continue;
    char path[768];
    snprintf(path, sizeof(path), "%s/%s", g.cwd, ent->d_name);
    struct stat st;
    if (stat(path, &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) add_item(1, ent->d_name, path);
    else if (ends_epub(ent->d_name)) add_item(2, ent->d_name, path);
  }
  closedir(dir);
}

static int library_rows(void) {
  int top = ui_top() + 120;
  int avail = g.sh - FOOT_H - 220 - top;
  int rows = avail / 64;
  return rows < 1 ? 1 : rows;
}

static int pack_rows(void) {
  int top = ui_top();
  int y = top + 150;
  int rows = (g.sh - FOOT_H - 150 - y) / 70;
  return rows < 1 ? 1 : rows;
}

static void draw_pager(int scroll, int total, int rows) {
  if (total <= rows) return;
  int half = (g.sw - 2 * MARGIN - 12) / 2;
  int y = g.sh - FOOT_H - 140;
  draw_button(MARGIN, y, half, 56, "Poprzednie", scroll > 0);
  draw_button(MARGIN + half + 12, y, half, 56, "Następne", scroll + rows < total);
}

static void draw_back(void) {
  draw_button(MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56, "Wstecz", 0);
}

static void draw_header(const char *title) {
  int top = ui_top();
  SetFont(g.font_small, DGRAY);
  DrawString(MARGIN, top + 8, "SABLEWORKS");
  SetFont(g.font_ui_b, BLACK);
  DrawString(MARGIN, top + 40, title);
}

static void draw_start(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header(APP_NAME);
  SetFont(g.font_ui, BLACK);
  DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 70,
               "Wybierz język książki i poziom. Potem krótka ankieta pomoże dobrać ćwiczenia.",
               ALIGN_LEFT);
  SetFont(g.font_small, DGRAY);
  DrawString(MARGIN, top + 190, "Język książki");
  int bw = (g.sw - 2 * MARGIN - 16) / 2;
  draw_button(MARGIN, top + 222, bw, 64, "Angielski", strcmp(g.lang, "en") == 0);
  draw_button(MARGIN + bw + 16, top + 222, bw, 64, "Niemiecki", strcmp(g.lang, "de") == 0);
  SetFont(g.font_small, DGRAY);
  DrawString(MARGIN, top + 310, "Poziom");
  int lw = (g.sw - 2 * MARGIN - 36) / 4;
  const char *levels[] = { "B1", "B2", "C1", "C2" };
  for (int i = 0; i < 4; i++) {
    draw_button(MARGIN + i * (lw + 12), top + 342, lw, 64, levels[i], strcmp(g.level, levels[i]) == 0);
  }
  if (g.lang[0] && g.level[0]) draw_button(MARGIN, top + 440, g.sw - 2 * MARGIN, 68, "Dalej", 1);
  if (g.last_book[0] || g.pref_done) draw_back();
  if (g.status[0]) {
    SetFont(g.font_ui, DGRAY);
    DrawTextRect(MARGIN, top + 530, g.sw - 2 * MARGIN, 80, g.status, ALIGN_LEFT);
  }
  FullUpdate();
}

static void draw_pref(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  if (g.pref_step <= 0) {
    draw_header("Profil nauki");
    SetFont(g.font_ui, BLACK);
    DrawTextRect(MARGIN, top + 110, g.sw - 2 * MARGIN, 160, profile_intro(), ALIGN_LEFT);
    draw_button(MARGIN, top + 300, g.sw - 2 * MARGIN, 68, "Zaczynam", 1);
    draw_button(MARGIN, top + 384, g.sw - 2 * MARGIN, 68, "Pomiń na razie", 0);
    FullUpdate();
    return;
  }
  if (g.pref_step <= 8) {
    char title[40];
    snprintf(title, sizeof(title), "Pytanie %d z 8", g.pref_step);
    draw_header(title);
    SetFont(g.font_ui, BLACK);
    DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 90, profile_question(g.pref_step - 1), ALIGN_LEFT);
    for (int i = 0; i < 4; i++) {
      draw_button(MARGIN, top + 210 + i * 78, g.sw - 2 * MARGIN, 68, profile_choice(g.pref_step - 1, i), 0);
    }
    FullUpdate();
    return;
  }
  if (g.pref_step == 9) {
    draw_header("Zadanie 1 z 3");
    SetFont(g.font_ui, BLACK);
    DrawTextRect(MARGIN, top + 110, g.sw - 2 * MARGIN, 70, "Które słowo nie pasuje do pozostałych?", ALIGN_LEFT);
    const char *opts[] = { "jabłko", "gruszka", "śliwka", "krzesło" };
    for (int i = 0; i < 4; i++) draw_button(MARGIN, top + 200 + i * 78, g.sw - 2 * MARGIN, 68, opts[i], 0);
    FullUpdate();
    return;
  }
  if (g.pref_step == 10) {
    draw_header("Zadanie 2 z 3");
    SetFont(g.font_ui, BLACK);
    if (!g.mini_phase) {
      DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 50, "Zapamiętaj układ słów.", ALIGN_LEFT);
      int half = (g.sw - 2 * MARGIN - 12) / 2;
      draw_button(MARGIN, top + 170, half, 80, "mapa", 0);
      draw_button(MARGIN + half + 12, top + 170, half, 80, "most", 0);
      draw_button(MARGIN, top + 266, half, 80, "lampa", 0);
      draw_button(MARGIN + half + 12, top + 266, half, 80, "klucz", 0);
      draw_button(MARGIN, top + 380, g.sw - 2 * MARGIN, 64, "Zapamiętałem", 1);
    } else {
      DrawTextRect(MARGIN, top + 110, g.sw - 2 * MARGIN, 60, "Które słowo było na dole po prawej?", ALIGN_LEFT);
      const char *opts[] = { "mapa", "most", "lampa", "klucz" };
      for (int i = 0; i < 4; i++) draw_button(MARGIN, top + 190 + i * 78, g.sw - 2 * MARGIN, 68, opts[i], 0);
    }
    FullUpdate();
    return;
  }
  draw_header("Zadanie 3 z 3");
  SetFont(g.font_ui, BLACK);
  if (!g.mini_phase) {
    DrawTextRect(MARGIN, top + 110, g.sw - 2 * MARGIN, 80, "Zapamiętaj kolejność: rzeka, kamień, ścieżka.", ALIGN_LEFT);
    draw_button(MARGIN, top + 230, g.sw - 2 * MARGIN, 68, "Zapamiętałem", 1);
  } else {
    DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 50, "Tapnij słowa w tej samej kolejności.", ALIGN_LEFT);
    const char *opts[] = { "ścieżka", "rzeka", "kamień" };
    for (int i = 0; i < 3; i++) {
      int used = (g.mini_pick >> i) & 1;
      draw_button(MARGIN, top + 170 + i * 78, g.sw - 2 * MARGIN, 68, opts[i], used);
    }
  }
  FullUpdate();
}

static void draw_profile(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header("Twój profil nauki");
  SetFont(g.font_ui, BLACK);
  if (!g.profile.done) {
    DrawTextRect(MARGIN, top + 110, g.sw - 2 * MARGIN, 80, "Profil jeszcze nie jest uzupełniony.", ALIGN_LEFT);
    draw_button(MARGIN, top + 220, g.sw - 2 * MARGIN, 68, "Wypełnij ankietę", 1);
    draw_back();
    FullUpdate();
    return;
  }
  char page[24];
  snprintf(page, sizeof(page), "Strona %d z 3", g.profile_page + 1);
  SetFont(g.font_small, DGRAY);
  DrawString(MARGIN, top + 88, page);
  SetFont(g.font_ui, BLACK);
  if (g.profile_page <= 0) {
    DrawTextRect(MARGIN, top + 120, g.sw - 2 * MARGIN, 120, profile_disclaimer(), ALIGN_LEFT);
    char line[160];
    snprintf(line, sizeof(line), "Sugestia główna: %s", profile_name(g.profile.primary));
    DrawTextRect(MARGIN, top + 260, g.sw - 2 * MARGIN, 40, line, ALIGN_LEFT);
    snprintf(line, sizeof(line), "Druga mocna strona: %s", profile_name(g.profile.secondary));
    DrawTextRect(MARGIN, top + 310, g.sw - 2 * MARGIN, 40, line, ALIGN_LEFT);
    DrawTextRect(MARGIN, top + 370, g.sw - 2 * MARGIN, 240, profile_blurb(g.profile.primary), ALIGN_LEFT);
  } else if (g.profile_page == 1) {
    SetFont(g.font_ui, BLACK);
    DrawTextRect(MARGIN, top + 120, g.sw - 2 * MARGIN, 200, profile_learn(g.profile.primary), ALIGN_LEFT);
    DrawTextRect(MARGIN, top + 340, g.sw - 2 * MARGIN, 220, profile_learn(g.profile.secondary), ALIGN_LEFT);
  } else {
    SetFont(g.font_ui, BLACK);
    DrawTextRect(MARGIN, top + 120, g.sw - 2 * MARGIN, 220, profile_tips(g.profile.primary), ALIGN_LEFT);
    DrawTextRect(MARGIN, top + 360, g.sw - 2 * MARGIN, 240, profile_tips(g.profile.secondary), ALIGN_LEFT);
  }
  int half = (g.sw - 2 * MARGIN - 12) / 2;
  draw_button(MARGIN, g.sh - FOOT_H - 140, half, 56, "Poprzednia", g.profile_page > 0);
  draw_button(MARGIN + half + 12, g.sh - FOOT_H - 140, half, 56, "Następna", g.profile_page < 2);
  draw_back();
  FullUpdate();
}

static void draw_home(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header(APP_NAME);
  SetFont(g.font_ui, BLACK);
  char line[160];
  snprintf(line, sizeof(line), "Język: %s    Poziom: %s",
           strcmp(g.lang, "de") == 0 ? "niemiecki" : "angielski", g.level);
  DrawString(MARGIN, top + 110, line);
  draw_button(MARGIN, top + 170, g.sw - 2 * MARGIN, 68, "Otwórz książkę", 1);
  int y = top + 254;
  if (g.last_book[0]) {
    draw_button(MARGIN, y, g.sw - 2 * MARGIN, 68, "Wróć do ostatniej książki", 0);
    y += 84;
  }
  if (g.pack_ready) {
    draw_button(MARGIN, y, g.sw - 2 * MARGIN, 68, "Wróć do paczek", 0);
    y += 84;
  }
  draw_button(MARGIN, y, g.sw - 2 * MARGIN, 68, "Zmień język lub poziom", 0);
  y += 84;
  draw_button(MARGIN, y, g.sw - 2 * MARGIN, 68, "Profil nauki", 0);
  y += 84;
  draw_button(MARGIN, y, g.sw - 2 * MARGIN, 68, "Powtórz ankietę", 0);
  if (g.status[0]) {
    SetFont(g.font_small, DGRAY);
    DrawTextRect(MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56, g.status, ALIGN_LEFT);
  }
  FullUpdate();
}

static void draw_library(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header("Biblioteka");
  SetFont(g.font_small, DGRAY);
  DrawString(MARGIN, top + 88, cwd_is_root() ? "Pamięć czytnika" : g.cwd);
  int rows = library_rows();
  int y = top + 120;
  for (int i = 0; i < rows; i++) {
    int idx = g.item_scroll + i;
    if (idx >= g.item_count) break;
    draw_button(MARGIN, y, g.sw - 2 * MARGIN, 56, g.items[idx].label, 0);
    y += 64;
  }
  draw_pager(g.item_scroll, g.item_count, rows);
  if (g.status[0]) {
    SetFont(g.font_small, DGRAY);
    DrawTextRect(MARGIN, g.sh - FOOT_H - 210, g.sw - 2 * MARGIN, 56, g.status, ALIGN_LEFT);
  }
  draw_back();
  FullUpdate();
}

static void draw_amount(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header("Zestaw słownictwa");
  char line[200];
  snprintf(line, sizeof(line), "Znaleziono %d pozycji w tej książce.", g.pack.found);
  SetFont(g.font_ui, BLACK);
  DrawTextRect(MARGIN, top + 110, g.sw - 2 * MARGIN, 60, line, ALIGN_LEFT);
  draw_button(MARGIN, top + 200, g.sw - 2 * MARGIN, 72, "Krótki zestaw (ok. 40)", 1);
  draw_button(MARGIN, top + 290, g.sw - 2 * MARGIN, 72, "Pełny zestaw", 0);
  draw_back();
  FullUpdate();
}

static void draw_known(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header("Odznacz znane słowa");
  SetFont(g.font_small, DGRAY);
  DrawString(MARGIN, top + 88, "Tapnij słowo, jeśli już je znasz.");
  int start = g.known_page * 10;
  int y = top + 120;
  for (int i = 0; i < 10; i++) {
    int idx = start + i;
    if (idx >= g.pack.count) break;
    char label[160];
    snprintf(label, sizeof(label), "%s%s  —  %s",
             g.pack.items[idx].known ? "[znam] " : "",
             g.pack.items[idx].lemma, g.pack.items[idx].gloss);
    fit_label(label, g.sw - 2 * MARGIN - 24);
    draw_button(MARGIN, y, g.sw - 2 * MARGIN, 52, label, g.pack.items[idx].known);
    y += 58;
  }
  int half = (g.sw - 2 * MARGIN - 12) / 2;
  draw_button(MARGIN, g.sh - FOOT_H - 210, half, 56, "Poprzednie", 0);
  draw_button(MARGIN + half + 12, g.sh - FOOT_H - 210, half, 56, "Dalej", 0);
  draw_button(MARGIN, g.sh - FOOT_H - 140, g.sw - 2 * MARGIN, 56, "Pomiń i zacznij", 1);
  draw_back();
  FullUpdate();
}

static void draw_packs(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header("Paczki słów");
  char line[160];
  snprintf(line, sizeof(line), "Do nauki: %d    Paczki: %d", study_active_count(&g.pack), study_batch_count(&g.pack));
  SetFont(g.font_ui, BLACK);
  DrawString(MARGIN, top + 100, line);
  int batches = study_batch_count(&g.pack);
  int y = top + 150;
  int rows = pack_rows();
  for (int i = 0; i < rows; i++) {
    int idx = g.item_scroll + i;
    if (idx >= batches) break;
    snprintf(line, sizeof(line), "Paczka %d", idx + 1);
    draw_button(MARGIN, y, g.sw - 2 * MARGIN, 60, line, 0);
    y += 70;
  }
  draw_pager(g.item_scroll, batches, rows);
  draw_button(MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56, "Inna książka", 0);
  FullUpdate();
}

static StudyItem *current_item(void) {
  int idx = study_item_at_batch(&g.pack, g.batch, g.slot);
  if (idx < 0) return NULL;
  return &g.pack.items[idx];
}

static void draw_card(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  StudyItem *item = current_item();
  draw_header("Karta");
  if (!item) {
    FullUpdate();
    return;
  }
  SetFont(g.font_ui_b, BLACK);
  DrawTextRect(MARGIN, top + 110, g.sw - 2 * MARGIN, 70, item->lemma, ALIGN_LEFT);
  SetFont(g.font_ui, BLACK);
  DrawTextRect(MARGIN, top + 190, g.sw - 2 * MARGIN, 70, item->gloss, ALIGN_LEFT);
  SetFont(g.font_small, DGRAY);
  DrawTextRect(MARGIN, top + 280, g.sw - 2 * MARGIN, 180, item->sentence, ALIGN_LEFT);
  char prog[80];
  snprintf(prog, sizeof(prog), "Zapoznanie %d", g.slot + 1);
  SetFont(g.font_small, DGRAY);
  DrawString(MARGIN, top + 88, prog);
  draw_button(MARGIN, g.sh - FOOT_H - 220, g.sw - 2 * MARGIN, 60, "Już znam", 0);
  draw_button(MARGIN, g.sh - FOOT_H - 148, g.sw - 2 * MARGIN, 60, "Dalej", 1);
  draw_back();
  FullUpdate();
}

static void draw_quiz(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  char qtitle[40];
  snprintf(qtitle, sizeof(qtitle), "%s %d z %d", g.retry_pass ? "Powtórka" : "Ćwiczenie", g.queue_pos + 1, g.queue_n);
  draw_header(qtitle);
  SetFont(g.font_ui, BLACK);
  if (g.exercise.kind == EX_MATCH) {
    DrawTextRect(MARGIN, top + 96, g.sw - 2 * MARGIN, 50, g.exercise.prompt, ALIGN_LEFT);
    SetFont(g.font_small, DGRAY);
    DrawTextRect(MARGIN, top + 146, g.sw - 2 * MARGIN, 40, g.exercise.hint, ALIGN_LEFT);
    int half = (g.sw - 2 * MARGIN - 12) / 2;
    for (int i = 0; i < g.exercise.pair_count; i++) {
      int right_done = 0;
      for (int p = 0; p < g.exercise.pair_count; p++) {
        if (g.match_done[p] && g.exercise.right_of[p] == i) right_done = 1;
      }
      draw_button(MARGIN, top + 200 + i * 70, half, 60, g.exercise.left[i], g.match_left == i || g.match_done[i]);
      draw_button(MARGIN + half + 12, top + 200 + i * 70, half, 60, g.exercise.right[i], right_done);
    }
    if (g.match_miss && !g.answered) {
      SetFont(g.font_small, DGRAY);
      DrawString(MARGIN, top + 200 + g.exercise.pair_count * 70 + 8, "Ta para nie pasuje. Spróbuj jeszcze raz.");
    }
  } else if (g.exercise.kind == EX_GRID && !g.grid_ready) {
    DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 50, "Zapamiętaj układ słów.", ALIGN_LEFT);
    int half = (g.sw - 2 * MARGIN - 12) / 2;
    draw_button(MARGIN, top + 170, half, 80, g.exercise.left[0], 0);
    draw_button(MARGIN + half + 12, top + 170, half, 80, g.exercise.left[1], 0);
    draw_button(MARGIN, top + 266, half, 80, g.exercise.left[2], 0);
    draw_button(MARGIN + half + 12, top + 266, half, 80, g.exercise.left[3], 0);
    draw_button(MARGIN, top + 380, g.sw - 2 * MARGIN, 64, "Zapamiętałem", 1);
  } else if (g.exercise.kind == EX_SEQUENCE && !g.seq_ready) {
    DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 50, g.exercise.prompt, ALIGN_LEFT);
    for (int i = 0; i < g.exercise.token_count; i++) {
      draw_button(MARGIN, top + 170 + i * 70, g.sw - 2 * MARGIN, 60, g.exercise.token[i], 0);
    }
    draw_button(MARGIN, top + 170 + g.exercise.token_count * 70 + 16, g.sw - 2 * MARGIN, 64, "Zapamiętałem", 1);
  } else if (g.exercise.kind == EX_SEQUENCE) {
    DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 50, "Tapnij słowa w zapamiętanej kolejności.", ALIGN_LEFT);
    for (int i = 0; i < g.exercise.token_count; i++) {
      int idx = g.exercise.token_order[i];
      draw_button(MARGIN, top + 170 + i * 70, g.sw - 2 * MARGIN, 60, g.exercise.token[idx], idx < g.seq_next);
    }
  } else if (g.exercise.kind == EX_ORDER) {
    DrawTextRect(MARGIN, top + 96, g.sw - 2 * MARGIN, 50, g.exercise.prompt, ALIGN_LEFT);
    SetFont(g.font_small, DGRAY);
    DrawTextRect(MARGIN, top + 150, g.sw - 2 * MARGIN, 50, g.exercise.hint, ALIGN_LEFT);
    SetFont(g.font_ui, BLACK);
    DrawTextRect(MARGIN, top + 210, g.sw - 2 * MARGIN, 50, g.order_built[0] ? g.order_built : "…", ALIGN_LEFT);
    for (int i = 0; i < g.exercise.token_count; i++) {
      int idx = g.exercise.token_order[i];
      draw_button(MARGIN, top + 280 + i * 64, g.sw - 2 * MARGIN, 56, g.exercise.token[idx], g.order_used[idx]);
    }
  } else {
    DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 150, g.exercise.prompt, ALIGN_LEFT);
    if (g.exercise.hint[0]) {
      SetFont(g.font_small, DGRAY);
      DrawTextRect(MARGIN, top + 250, g.sw - 2 * MARGIN, 120, g.exercise.hint, ALIGN_LEFT);
    }
    int y = top + 390;
    for (int i = 0; i < 4; i++) {
      int selected = g.answered && (i == g.exercise.correct || (!g.last_ok && i == g.chosen));
      draw_button(MARGIN, y, g.sw - 2 * MARGIN, 58, g.exercise.choice[i], selected);
      y += 66;
    }
  }
  if (g.answered) {
    SetFont(g.font_ui, BLACK);
    if (!g.last_ok && g.exercise.kind == EX_ORDER && g.order_expect[0]) {
      char line[220];
      snprintf(line, sizeof(line), "Poprawnie: %s", g.order_expect);
      DrawString(MARGIN, g.sh - FOOT_H - 190, line);
    }
    DrawString(MARGIN, g.sh - FOOT_H - 150,
               g.last_ok ? "Dobrze. Tapnij, aby iść dalej."
                         : (g.exercise.kind == EX_MATCH ? "Część par wymaga powtórki. Tapnij, aby iść dalej."
                                                        : "Jeszcze raz później. Tapnij, aby iść dalej."));
  }
  draw_back();
  FullUpdate();
}

static void draw_done(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header("Paczka skończona");
  char line[160];
  snprintf(line, sizeof(line), "Dobrze: %d    Błędy: %d", g.session_right, g.session_wrong);
  SetFont(g.font_ui, BLACK);
  DrawTextRect(MARGIN, top + 120, g.sw - 2 * MARGIN, 60, line, ALIGN_LEFT);
  draw_button(MARGIN, top + 220, g.sw - 2 * MARGIN, 68, "Wróć do paczek", 1);
  {
    int ids[16];
    int n = study_batch_ids(&g.pack, g.batch, ids, 16);
    int retry = 0;
    for (int i = 0; i < n; i++) if (g.pack.items[ids[i]].retry) retry = 1;
    draw_button(MARGIN, top + 304, g.sw - 2 * MARGIN, 68, retry ? "Powtórz błędne" : "Powtórz tę paczkę", 0);
  }
  FullUpdate();
}

static void draw_current(void) {
  if (g.screen == SCR_SPLASH) draw_splash();
  else if (g.screen == SCR_START) draw_start();
  else if (g.screen == SCR_PREF) draw_pref();
  else if (g.screen == SCR_HOME) draw_home();
  else if (g.screen == SCR_LIBRARY) draw_library();
  else if (g.screen == SCR_AMOUNT) draw_amount();
  else if (g.screen == SCR_KNOWN) draw_known();
  else if (g.screen == SCR_PACKS) draw_packs();
  else if (g.screen == SCR_CARD) draw_card();
  else if (g.screen == SCR_QUIZ) draw_quiz();
  else if (g.screen == SCR_DONE) draw_done();
  else if (g.screen == SCR_PROFILE) draw_profile();
}

static void start_card(void) {
  g.showing_card = 1;
  g.answered = 0;
  g.intro = 1;
  g.screen = SCR_CARD;
}

static void reset_quiz_state(void) {
  g.answered = 0;
  g.chosen = -1;
  g.match_left = -1;
  g.match_miss = 0;
  g.grid_ready = 0;
  g.seq_ready = 0;
  g.seq_next = 0;
  g.order_next = 0;
  g.order_built[0] = '\0';
  memset(g.match_done, 0, sizeof(g.match_done));
  memset(g.match_bad, 0, sizeof(g.match_bad));
  memset(g.order_used, 0, sizeof(g.order_used));
  g.order_expect[0] = '\0';
}

static void show_queue_item(void) {
  if (g.queue_pos < 0 || g.queue_pos >= g.queue_n) {
    g.screen = SCR_DONE;
    persist_pack();
    return;
  }
  g.exercise = g.queue[g.queue_pos];
  reset_quiz_state();
  g.intro = 0;
  g.screen = SCR_QUIZ;
}

static void shuffle_queue(unsigned seed) {
  for (int i = g.queue_n - 1; i > 0; i--) {
    seed = seed * 1664525u + 1013904223u;
    int j = (int)(seed % (unsigned)(i + 1));
    Exercise tmp = g.queue[i];
    g.queue[i] = g.queue[j];
    g.queue[j] = tmp;
  }
}

static void build_queue(int retry_only) {
  int ids[16];
  int n = study_batch_ids(&g.pack, g.batch, ids, 16);
  g.queue_n = 0;
  unsigned seed = (unsigned)(g.book_hash + (unsigned)g.batch * 31u + (retry_only ? 91u : 7u));
  for (int i = 0; i < n && g.queue_n < 28; i++) {
    if (retry_only && !g.pack.items[ids[i]].retry) continue;
    study_make_exercise(&g.pack, ids[i], &g.mix, seed + (unsigned)ids[i] * 17u, &g.queue[g.queue_n++]);
  }
  if (!retry_only && n >= 4 && g.queue_n < 28) {
    study_make_match(&g.pack, ids, n > 4 ? 4 : n, seed + 3u, &g.queue[g.queue_n++]);
  }
  if (!retry_only && n >= 4 && g.queue_n < 28) {
    study_make_grid(&g.pack, ids, 4, seed + 5u, &g.queue[g.queue_n++]);
  }
  if (!retry_only && n >= 3 && g.queue_n < 28) {
    study_make_sequence(&g.pack, ids, n > 4 ? 4 : n, seed + 9u, &g.queue[g.queue_n++]);
  }
  if (!retry_only && n >= 2 && g.queue_n < 28) {
    int rhythm_at = ids[(int)(seed % (unsigned)n)];
    study_make_kind(&g.pack, rhythm_at, EX_RHYTHM, seed + 11u, &g.queue[g.queue_n++]);
  }
  if (!retry_only) {
    for (int i = 0; i < n && g.queue_n < 28; i++) {
      if (!g.pack.items[ids[i]].phrase) continue;
      study_make_kind(&g.pack, ids[i], EX_ORDER, seed + 15u + (unsigned)i, &g.queue[g.queue_n++]);
      break;
    }
  }
  shuffle_queue(seed + 13u);
  g.queue_pos = 0;
}

static void start_quiz_round(void) {
  g.intro = 0;
  build_queue(0);
  if (g.queue_n <= 0) {
    g.screen = SCR_DONE;
    persist_pack();
    return;
  }
  show_queue_item();
}

static void advance_slot(void) {
  if (g.intro) {
    int next = study_next_in_batch(&g.pack, g.batch, g.slot);
    if (next < 0) {
      start_quiz_round();
      return;
    }
    g.slot = next;
    start_card();
    return;
  }
  g.queue_pos++;
  if (g.queue_pos < g.queue_n) {
    show_queue_item();
    return;
  }
  g.screen = SCR_DONE;
  persist_pack();
}

static void mark_result(int idx, int ok) {
  if (idx < 0 || idx >= g.pack.count) return;
  if (ok) {
    g.pack.items[idx].right++;
    g.pack.items[idx].retry = 0;
    g.session_right++;
  } else {
    g.pack.items[idx].wrong++;
    g.pack.items[idx].retry = 1;
    g.session_wrong++;
  }
}

static void finish_profile(void) {
  profile_finish(&g.profile);
  g.pref_done = 1;
  pref_from_profile(&g.mix, &g.profile);
  save_prefs();
  g.profile_page = 0;
  g.screen = SCR_PROFILE;
}

static int open_book_path(const char *path) {
  if (!g.lang[0] || !g.level[0]) {
    g.screen = SCR_START;
    return 0;
  }
  ShowHourglass();
  if (!ensure_lexicon()) {
    HideHourglass();
    g.screen = SCR_HOME;
    return 0;
  }
  size_t sz = 0;
  unsigned char *buf = NULL;
  int owned = 0;
  if (strcmp(path, "sample:en") == 0) {
    buf = (unsigned char *)SAMPLE_EN_EPUB;
    sz = SAMPLE_EN_EPUB_len;
  } else if (strcmp(path, "sample:de") == 0) {
    buf = (unsigned char *)SAMPLE_DE_EPUB;
    sz = SAMPLE_DE_EPUB_len;
  } else {
    buf = read_all(path, &sz);
    owned = 1;
  }
  if (!buf) {
    HideHourglass();
    safe_copy(g.status, sizeof(g.status), "Nie udało się odczytać książki.");
    return 0;
  }
  g.book_hash = fnv64(buf, sz);
  char cached[640];
  cache_path(cached, sizeof(cached));
  if (g.pack_ready) study_pack_free(&g.pack);
  g.pack_ready = 0;
  if (study_load(&g.pack, cached)) {
    if (owned) free(buf);
    g.pack_ready = 1;
  } else {
    if (g.book_ready) book_free(&g.book);
    char err[160];
    int ok = epub_load_mem(buf, sz, &g.book, err, sizeof(err));
    if (owned) free(buf);
    if (!ok) {
      HideHourglass();
      safe_copy(g.status, sizeof(g.status), err);
      g.screen = SCR_LIBRARY;
      return 0;
    }
    g.book_ready = 1;
    study_build(&g.book, &g.lex, g.lang, g.level, &g.pack);
    g.pack_ready = 1;
    persist_pack();
  }
  safe_copy(g.book_path, sizeof(g.book_path), path);
  safe_copy(g.last_book, sizeof(g.last_book), path);
  HideHourglass();
  if (g.pack.found < 1) {
    g.pack_ready = 0;
    study_pack_free(&g.pack);
    safe_copy(g.status, sizeof(g.status), "W tej książce nie znaleziono słownictwa na ten poziom.");
    g.screen = SCR_HOME;
    return 0;
  }
  save_prefs();
  g.status[0] = '\0';
  g.screen = SCR_AMOUNT;
  return 1;
}

static void handle_tap(int x, int y) {
  int top = ui_top();
  if (g.screen == SCR_START) {
    int bw = (g.sw - 2 * MARGIN - 16) / 2;
    if (hit_button(x, y, MARGIN, top + 222, bw, 64)) {
      if (strcmp(g.lang, "en") != 0) g.last_book[0] = '\0';
      safe_copy(g.lang, sizeof(g.lang), "en");
    } else if (hit_button(x, y, MARGIN + bw + 16, top + 222, bw, 64)) {
      if (strcmp(g.lang, "de") != 0) g.last_book[0] = '\0';
      safe_copy(g.lang, sizeof(g.lang), "de");
    }
    int lw = (g.sw - 2 * MARGIN - 36) / 4;
    const char *levels[] = { "B1", "B2", "C1", "C2" };
    for (int i = 0; i < 4; i++) {
      if (hit_button(x, y, MARGIN + i * (lw + 12), top + 342, lw, 64)) safe_copy(g.level, sizeof(g.level), levels[i]);
    }
    if (g.lang[0] && g.level[0] && hit_button(x, y, MARGIN, top + 440, g.sw - 2 * MARGIN, 68)) {
      if (g.pack_ready) {
        study_pack_free(&g.pack);
        g.pack_ready = 0;
      }
      save_prefs();
      g.screen = g.pref_done ? SCR_HOME : SCR_PREF;
      g.pref_step = 0;
    } else if ((g.last_book[0] || g.pref_done) &&
               hit_button(x, y, MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56)) {
      g.screen = SCR_HOME;
    }
    draw_current();
    return;
  }
  if (g.screen == SCR_PREF) {
    if (g.pref_step <= 0) {
      if (hit_button(x, y, MARGIN, top + 300, g.sw - 2 * MARGIN, 68)) {
        profile_reset(&g.profile);
        g.pref_step = 1;
        g.mini_phase = 0;
        g.mini_pick = 0;
      } else if (hit_button(x, y, MARGIN, top + 384, g.sw - 2 * MARGIN, 68)) {
        profile_reset(&g.profile);
        pref_default(&g.mix);
        g.pref_done = 1;
        g.profile.done = 0;
        g.screen = SCR_HOME;
        save_prefs();
      }
    } else if (g.pref_step <= 8) {
      for (int i = 0; i < 4; i++) {
        if (hit_button(x, y, MARGIN, top + 210 + i * 78, g.sw - 2 * MARGIN, 68)) {
          profile_apply_choice(&g.profile, g.pref_step - 1, i);
          g.pref_step++;
          break;
        }
      }
    } else if (g.pref_step == 9) {
      for (int i = 0; i < 4; i++) {
        if (hit_button(x, y, MARGIN, top + 200 + i * 78, g.sw - 2 * MARGIN, 68)) {
          if (i == 3) profile_add(&g.profile, MI_LOGIC, 4);
          g.pref_step = 10;
          g.mini_phase = 0;
          break;
        }
      }
    } else if (g.pref_step == 10) {
      if (!g.mini_phase) {
        if (hit_button(x, y, MARGIN, top + 380, g.sw - 2 * MARGIN, 64)) g.mini_phase = 1;
      } else {
        for (int i = 0; i < 4; i++) {
          if (hit_button(x, y, MARGIN, top + 190 + i * 78, g.sw - 2 * MARGIN, 68)) {
            if (i == 3) profile_add(&g.profile, MI_SPATIAL, 4);
            g.pref_step = 11;
            g.mini_phase = 0;
            g.mini_pick = 0;
            break;
          }
        }
      }
    } else if (g.pref_step == 11) {
      if (!g.mini_phase) {
        if (hit_button(x, y, MARGIN, top + 230, g.sw - 2 * MARGIN, 68)) g.mini_phase = 1;
      } else {
        const int expect[] = { 1, 2, 0 };
        for (int i = 0; i < 3; i++) {
          if (!hit_button(x, y, MARGIN, top + 170 + i * 78, g.sw - 2 * MARGIN, 68)) continue;
          if ((g.mini_pick >> i) & 1) break;
          int step = 0;
          for (int b = 0; b < 3; b++) if ((g.mini_pick >> b) & 1) step++;
          if (i == expect[step]) {
            g.mini_pick |= 1 << i;
            if (step == 2) {
              profile_add(&g.profile, MI_BODY, 4);
              profile_add(&g.profile, MI_MUSIC, 1);
              finish_profile();
            }
          } else {
            finish_profile();
          }
          break;
        }
      }
    }
    draw_current();
    return;
  }
  if (g.screen == SCR_PROFILE) {
    if (!g.profile.done && hit_button(x, y, MARGIN, top + 220, g.sw - 2 * MARGIN, 68)) {
      g.pref_step = 0;
      g.screen = SCR_PREF;
    } else {
      int half = (g.sw - 2 * MARGIN - 12) / 2;
      if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 140, half, 56) && g.profile_page > 0) g.profile_page--;
      else if (hit_button(x, y, MARGIN + half + 12, g.sh - FOOT_H - 140, half, 56) && g.profile_page < 2) g.profile_page++;
      else if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56)) g.screen = SCR_HOME;
    }
    draw_current();
    return;
  }
  if (g.screen == SCR_HOME) {
    int hy = top + 170;
    if (hit_button(x, y, MARGIN, hy, g.sw - 2 * MARGIN, 68)) {
      scan_library();
      g.screen = SCR_LIBRARY;
    } else {
      hy += 84;
      if (g.last_book[0] && hit_button(x, y, MARGIN, hy, g.sw - 2 * MARGIN, 68)) {
        open_book_path(g.last_book);
      } else {
        if (g.last_book[0]) hy += 84;
        if (g.pack_ready && hit_button(x, y, MARGIN, hy, g.sw - 2 * MARGIN, 68)) {
          g.item_scroll = 0;
          g.screen = SCR_PACKS;
        } else {
          if (g.pack_ready) hy += 84;
          if (hit_button(x, y, MARGIN, hy, g.sw - 2 * MARGIN, 68)) {
            g.screen = SCR_START;
          } else if (hit_button(x, y, MARGIN, hy + 84, g.sw - 2 * MARGIN, 68)) {
            g.profile_page = 0;
            g.screen = SCR_PROFILE;
          } else if (hit_button(x, y, MARGIN, hy + 168, g.sw - 2 * MARGIN, 68)) {
            g.pref_step = 0;
            g.mini_phase = 0;
            g.mini_pick = 0;
            profile_reset(&g.profile);
            g.screen = SCR_PREF;
          }
        }
      }
    }
    draw_current();
    return;
  }
  if (g.screen == SCR_LIBRARY) {
    int rows = library_rows();
    int y0 = top + 120;
    for (int i = 0; i < rows; i++) {
      int idx = g.item_scroll + i;
      if (idx >= g.item_count) break;
      if (!hit_button(x, y, MARGIN, y0, g.sw - 2 * MARGIN, 56)) {
        y0 += 64;
        continue;
      }
      BrowseItem *item = &g.items[idx];
      if (item->kind == 0) {
        library_parent();
        scan_library();
      } else if (item->kind == 1) {
        safe_copy(g.cwd, sizeof(g.cwd), item->path);
        scan_library();
      } else {
        open_book_path(item->path);
      }
      draw_current();
      return;
    }
    int half = (g.sw - 2 * MARGIN - 12) / 2;
    int py = g.sh - FOOT_H - 140;
    if (hit_button(x, y, MARGIN, py, half, 56)) {
      g.item_scroll -= rows;
      if (g.item_scroll < 0) g.item_scroll = 0;
    } else if (hit_button(x, y, MARGIN + half + 12, py, half, 56)) {
      if (g.item_scroll + rows < g.item_count) g.item_scroll += rows;
    } else if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56)) {
      g.screen = SCR_HOME;
    }
    draw_current();
    return;
  }
  if (g.screen == SCR_AMOUNT) {
    if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56)) {
      g.screen = SCR_HOME;
      draw_current();
      return;
    }
    if (hit_button(x, y, MARGIN, top + 200, g.sw - 2 * MARGIN, 72)) study_apply_set(&g.pack, 0);
    else if (hit_button(x, y, MARGIN, top + 290, g.sw - 2 * MARGIN, 72)) study_apply_set(&g.pack, 1);
    else return;
    persist_pack();
    g.known_page = 0;
    g.screen = SCR_KNOWN;
    draw_current();
    return;
  }
  if (g.screen == SCR_KNOWN) {
    int start = g.known_page * 10;
    int y0 = top + 120;
    for (int i = 0; i < 10; i++) {
      int idx = start + i;
      if (idx >= g.pack.count) break;
      if (hit_button(x, y, MARGIN, y0, g.sw - 2 * MARGIN, 52)) {
        g.pack.items[idx].known = !g.pack.items[idx].known;
        persist_pack();
        draw_current();
        return;
      }
      y0 += 58;
    }
    int half = (g.sw - 2 * MARGIN - 12) / 2;
    if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 210, half, 56)) {
      if (g.known_page > 0) g.known_page--;
    } else if (hit_button(x, y, MARGIN + half + 12, g.sh - FOOT_H - 210, half, 56)) {
      if ((g.known_page + 1) * 10 < g.pack.count) g.known_page++;
      else {
        persist_pack();
        g.item_scroll = 0;
        g.screen = SCR_PACKS;
      }
    } else if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 140, g.sw - 2 * MARGIN, 56)) {
      persist_pack();
      g.item_scroll = 0;
      g.screen = SCR_PACKS;
    } else if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56)) {
      g.screen = SCR_AMOUNT;
    }
    draw_current();
    return;
  }
  if (g.screen == SCR_PACKS) {
    int batches = study_batch_count(&g.pack);
    int y0 = top + 150;
    int rows = pack_rows();
    for (int i = 0; i < rows; i++) {
      int idx = g.item_scroll + i;
      if (idx >= batches) break;
      if (hit_button(x, y, MARGIN, y0, g.sw - 2 * MARGIN, 60)) {
        g.batch = idx;
        g.slot = 0;
        g.session_right = 0;
        g.session_wrong = 0;
        g.retry_pass = 0;
        g.intro = 1;
        study_clear_retry(&g.pack, g.batch);
        if (study_item_at_batch(&g.pack, g.batch, 0) < 0) g.screen = SCR_DONE;
        else start_card();
        draw_current();
        return;
      }
      y0 += 70;
    }
    int half = (g.sw - 2 * MARGIN - 12) / 2;
    int py = g.sh - FOOT_H - 140;
    if (hit_button(x, y, MARGIN, py, half, 56)) {
      g.item_scroll -= rows;
      if (g.item_scroll < 0) g.item_scroll = 0;
    } else if (hit_button(x, y, MARGIN + half + 12, py, half, 56)) {
      if (g.item_scroll + rows < batches) g.item_scroll += rows;
    } else if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56)) {
      scan_library();
      g.screen = SCR_LIBRARY;
    }
    draw_current();
    return;
  }
  if (g.screen == SCR_CARD) {
    if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 220, g.sw - 2 * MARGIN, 60)) {
      StudyItem *item = current_item();
      if (item) {
        item->known = 1;
        item->retry = 0;
      }
      persist_pack();
      if (study_item_at_batch(&g.pack, g.batch, g.slot) >= 0) {
        start_card();
      } else {
        int ids[16];
        int left = study_batch_ids(&g.pack, g.batch, ids, 16);
        if (left <= 0) {
          g.screen = SCR_DONE;
          persist_pack();
        } else if (g.slot > 0 && study_item_at_batch(&g.pack, g.batch, g.slot - 1) >= 0) {
          advance_slot();
        } else {
          g.slot = 0;
          if (study_item_at_batch(&g.pack, g.batch, 0) >= 0) start_card();
          else start_quiz_round();
        }
      }
    } else if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 148, g.sw - 2 * MARGIN, 60)) {
      advance_slot();
    } else if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56)) {
      g.screen = SCR_PACKS;
    }
    draw_current();
    return;
  }
  if (g.screen == SCR_QUIZ) {
    if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 70, g.sw - 2 * MARGIN, 56)) {
      g.screen = SCR_PACKS;
      draw_current();
      return;
    }
    if (g.answered) {
      advance_slot();
      draw_current();
      return;
    }
    if (g.exercise.kind == EX_MATCH) {
      int half = (g.sw - 2 * MARGIN - 12) / 2;
      for (int i = 0; i < g.exercise.pair_count; i++) {
        if (hit_button(x, y, MARGIN, top + 200 + i * 70, half, 60) && !g.match_done[i]) {
          g.match_left = i;
          draw_current();
          return;
        }
        if (hit_button(x, y, MARGIN + half + 12, top + 200 + i * 70, half, 60) && g.match_left >= 0) {
          int left = g.match_left;
          int ok = g.exercise.right_of[left] == i;
          if (ok) {
            g.match_done[left] = 1;
            mark_result(g.exercise.item_ids[left], g.match_bad[left] ? 0 : 1);
          } else {
            g.match_miss = 1;
            if (!g.match_bad[left]) {
              g.match_bad[left] = 1;
              mark_result(g.exercise.item_ids[left], 0);
            }
          }
          g.match_left = -1;
          int done = 1;
          for (int p = 0; p < g.exercise.pair_count; p++) if (!g.match_done[p]) done = 0;
          if (done) {
            g.answered = 1;
            g.last_ok = !g.match_miss;
          }
          persist_pack();
          draw_current();
          return;
        }
      }
      return;
    }
    if (g.exercise.kind == EX_GRID && !g.grid_ready) {
      if (hit_button(x, y, MARGIN, top + 380, g.sw - 2 * MARGIN, 64)) g.grid_ready = 1;
      draw_current();
      return;
    }
    if (g.exercise.kind == EX_SEQUENCE && !g.seq_ready) {
      if (hit_button(x, y, MARGIN, top + 170 + g.exercise.token_count * 70 + 16, g.sw - 2 * MARGIN, 64)) {
        g.seq_ready = 1;
      }
      draw_current();
      return;
    }
    if (g.exercise.kind == EX_SEQUENCE) {
      for (int i = 0; i < g.exercise.token_count; i++) {
        if (!hit_button(x, y, MARGIN, top + 170 + i * 70, g.sw - 2 * MARGIN, 60)) continue;
        int idx = g.exercise.token_order[i];
        int ok = idx == g.seq_next;
        if (!ok) {
          mark_result(g.exercise.item_ids[g.seq_next], 0);
          g.answered = 1;
          g.last_ok = 0;
        } else {
          g.seq_next++;
          if (g.seq_next >= g.exercise.token_count) {
            for (int p = 0; p < g.exercise.token_count; p++) mark_result(g.exercise.item_ids[p], 1);
            g.answered = 1;
            g.last_ok = 1;
          }
        }
        persist_pack();
        draw_current();
        return;
      }
      return;
    }
    if (g.exercise.kind == EX_ORDER) {
      for (int i = 0; i < g.exercise.token_count; i++) {
        if (!hit_button(x, y, MARGIN, top + 280 + i * 64, g.sw - 2 * MARGIN, 56)) continue;
        int idx = g.exercise.token_order[i];
        if (g.order_used[idx]) return;
        g.order_used[idx] = 1;
        {
          size_t used = strlen(g.order_built);
          if (used && used + 1 < sizeof(g.order_built)) g.order_built[used++] = ' ';
          snprintf(g.order_built + used, sizeof(g.order_built) - used, "%s", g.exercise.token[idx]);
        }
        g.order_next++;
        if (g.order_next >= g.exercise.token_count) {
          int ok = 1;
          g.order_expect[0] = '\0';
          for (int t = 0; t < g.exercise.token_count; t++) {
            if (t) strncat(g.order_expect, " ", sizeof(g.order_expect) - strlen(g.order_expect) - 1);
            strncat(g.order_expect, g.exercise.token[t], sizeof(g.order_expect) - strlen(g.order_expect) - 1);
          }
          if (strcmp(g.order_built, g.order_expect) != 0) ok = 0;
          mark_result(g.exercise.item_index, ok);
          g.answered = 1;
          g.last_ok = ok;
          persist_pack();
        }
        draw_current();
        return;
      }
      return;
    }
    int y0 = top + 390;
    for (int i = 0; i < 4; i++) {
      if (hit_button(x, y, MARGIN, y0, g.sw - 2 * MARGIN, 58)) {
        g.answered = 1;
        g.chosen = i;
        g.last_ok = i == g.exercise.correct;
        mark_result(g.exercise.item_index, g.last_ok);
        persist_pack();
        draw_current();
        return;
      }
      y0 += 66;
    }
    return;
  }
  if (g.screen == SCR_DONE) {
    if (hit_button(x, y, MARGIN, top + 220, g.sw - 2 * MARGIN, 68)) g.screen = SCR_PACKS;
    else if (hit_button(x, y, MARGIN, top + 304, g.sw - 2 * MARGIN, 68)) {
      int ids[16];
      int n = study_batch_ids(&g.pack, g.batch, ids, 16);
      int retry = 0;
      for (int i = 0; i < n; i++) if (g.pack.items[ids[i]].retry) retry = 1;
      g.session_right = 0;
      g.session_wrong = 0;
      if (retry) {
        g.retry_pass = 1;
        build_queue(1);
        if (g.queue_n > 0) show_queue_item();
        else g.screen = SCR_PACKS;
      } else {
        g.slot = 0;
        g.retry_pass = 0;
        study_clear_retry(&g.pack, g.batch);
        start_card();
      }
    }
    draw_current();
  }
}

int main_handler(int type, int par1, int par2) {
  if (type == EVT_INIT) {
    memset(&g, 0, sizeof(g));
    g.sw = ScreenWidth();
    g.sh = ScreenHeight();
    g.screen = SCR_SPLASH;
    pref_default(&g.mix);
    load_prefs();
    find_data_dir();
    safe_copy(g.cwd, sizeof(g.cwd), "/mnt/ext1");
    init_splash_logos();
    g.font_ui = OpenFont(DEFAULTFONT, 26, 1);
    g.font_ui_b = OpenFont(DEFAULTFONTB, 32, 1);
    g.font_small = OpenFont(DEFAULTFONT, 20, 1);
    g.font_credit = OpenFont(DEFAULTFONT, 18, 1);
    if (!g.font_ui_b) g.font_ui_b = g.font_ui;
    draw_splash();
    SetHardTimer(SPLASH_TIMER, splash_timer, SPLASH_BRAND_MS);
    return 0;
  }
  if (type == EVT_EXIT) {
    ClearTimer(splash_timer);
    save_prefs();
    persist_pack();
    if (g.book_ready) book_free(&g.book);
    if (g.lex_ready) lexicon_free(&g.lex);
    lexicon_free_levels();
    if (g.pack_ready) study_pack_free(&g.pack);
    free_items();
    return 0;
  }
  if (type == EVT_SHOW || type == EVT_REPAINT) {
    draw_current();
    return 0;
  }
  if (g.screen == SCR_SPLASH) {
    if (type == EVT_KEYPRESS && par1 == KEY_HOME) {
      CloseApp();
      return 0;
    }
    if (type == EVT_POINTERUP || type == EVT_KEYPRESS) splash_finish();
    return 0;
  }
  if (type == EVT_KEYPRESS) {
    if (par1 == KEY_HOME) {
      CloseApp();
      return 0;
    }
    if (par1 == KEY_BACK) {
      if (g.screen == SCR_LIBRARY) {
        if (!cwd_is_root()) {
          library_parent();
          scan_library();
        } else g.screen = SCR_HOME;
      } else if (g.screen == SCR_PACKS || g.screen == SCR_AMOUNT) g.screen = SCR_HOME;
      else if (g.screen == SCR_KNOWN) g.screen = SCR_AMOUNT;
      else if (g.screen == SCR_CARD || g.screen == SCR_QUIZ || g.screen == SCR_DONE) g.screen = SCR_PACKS;
      else if (g.screen == SCR_PROFILE) g.screen = SCR_HOME;
      else if (g.screen == SCR_START && g.pref_done) g.screen = SCR_HOME;
      else if (g.screen == SCR_HOME || g.screen == SCR_START) CloseApp();
      else g.screen = SCR_HOME;
      draw_current();
      return 0;
    }
    if (g.screen == SCR_LIBRARY || g.screen == SCR_PACKS) {
      int rows = g.screen == SCR_LIBRARY ? library_rows() : pack_rows();
      int total = g.screen == SCR_LIBRARY ? g.item_count : study_batch_count(&g.pack);
      if (par1 == KEY_NEXT || par1 == KEY_DOWN) {
        if (g.item_scroll + rows < total) g.item_scroll += rows;
      } else if (par1 == KEY_PREV || par1 == KEY_UP) {
        g.item_scroll -= rows;
        if (g.item_scroll < 0) g.item_scroll = 0;
      }
      draw_current();
      return 0;
    }
  }
  if (type == EVT_POINTERUP) handle_tap(par1, par2);
  return 0;
}

int main(int argc, char **argv) {
  (void)argc;
  (void)argv;
  InkViewMain(main_handler);
  return 0;
}
