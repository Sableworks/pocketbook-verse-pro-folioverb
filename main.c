#include "inkview.h"
#include "analyze.h"
#include "epub.h"
#include "lexicon.h"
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
  SCR_DONE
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
  int pref_step;
  int pref_done;
  BrowseItem *items;
  int item_count;
  int item_scroll;
  char cwd[768];
  int known_page;
  int batch;
  int slot;
  int showing_card;
  Exercise exercise;
  int answered;
  int chosen;
  int last_ok;
  int retry_pass;
  int session_right;
  int session_wrong;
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

static int hit_button(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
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
                   "lang=%s\nlevel=%s\npref=%d\nmeaning=%d\ncloze=%d\nphrase=%d\nreverse=%d\nbook=%s\n",
                   g.lang, g.level, g.pref_done, g.mix.meaning, g.mix.cloze, g.mix.phrase, g.mix.reverse,
                   g.last_book);
  if (n > 0) {
    if (iv) iv_fwrite(buf, 1, n, f);
    else fwrite(buf, 1, (size_t)n, f);
  }
  close_file(f, iv);
}

static void load_prefs(void) {
  pref_default(&g.mix);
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
    else if (strncmp(line, "meaning=", 8) == 0) g.mix.meaning = atoi(line + 8);
    else if (strncmp(line, "cloze=", 6) == 0) g.mix.cloze = atoi(line + 6);
    else if (strncmp(line, "phrase=", 7) == 0) g.mix.phrase = atoi(line + 7);
    else if (strncmp(line, "reverse=", 8) == 0) g.mix.reverse = atoi(line + 8);
    else if (strncmp(line, "book=", 5) == 0) {
      safe_copy(g.last_book, sizeof(g.last_book), line + 5);
      g.last_book[strcspn(g.last_book, "\r\n")] = '\0';
    }
  }
  close_file(f, iv);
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
  return 1;
}

static void cache_path(char *out, int cap) {
  mkdir(CACHE_DIR, 0755);
  snprintf(out, (size_t)cap, "%s/%llx-%s-%s.svp", CACHE_DIR, g.book_hash, g.lang, g.level);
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
               "Wybierz język książki i poziom. Potem wrzucisz EPUB i przećwiczysz słownictwo.",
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

static const char *PREF_Q[] = {
  "Wolisz najpierw zobaczyć polskie znaczenie?",
  "Wolisz lukę w zdaniu z książki?",
  "Wolisz ćwiczyć całe wyrażenia?",
  "Wolisz iść od polskiego do języka książki?"
};

static void draw_pref(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header("Jak wolisz ćwiczyć?");
  SetFont(g.font_ui, BLACK);
  DrawTextRect(MARGIN, top + 110, g.sw - 2 * MARGIN, 80, PREF_Q[g.pref_step], ALIGN_LEFT);
  draw_button(MARGIN, top + 230, g.sw - 2 * MARGIN, 68, "Tak, częściej", 0);
  draw_button(MARGIN, top + 314, g.sw - 2 * MARGIN, 68, "Raczej nie", 0);
  draw_button(MARGIN, top + 420, g.sw - 2 * MARGIN, 68, "Pomiń test", 0);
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
  draw_button(MARGIN, y, g.sw - 2 * MARGIN, 68, "Powtórz test ćwiczeń", 0);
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
  draw_button(MARGIN, g.sh - FOOT_H - 220, g.sw - 2 * MARGIN, 60, "Już znam", 0);
  draw_button(MARGIN, g.sh - FOOT_H - 148, g.sw - 2 * MARGIN, 60, "Ćwicz", 1);
  draw_back();
  FullUpdate();
}

static void draw_quiz(void) {
  int top = ui_top();
  ClearScreen();
  FillArea(0, 0, g.sw, g.sh, WHITE);
  draw_header("Ćwiczenie");
  SetFont(g.font_ui, BLACK);
  DrawTextRect(MARGIN, top + 100, g.sw - 2 * MARGIN, 150, g.exercise.prompt, ALIGN_LEFT);
  if (g.exercise.hint[0] && g.exercise.kind != EX_CLOZE && g.exercise.kind != EX_PHRASE) {
    SetFont(g.font_small, DGRAY);
    DrawTextRect(MARGIN, top + 250, g.sw - 2 * MARGIN, 120, g.exercise.hint, ALIGN_LEFT);
  }
  int y = top + 390;
  for (int i = 0; i < 4; i++) {
    int selected = g.answered && (i == g.exercise.correct || (!g.last_ok && i == g.chosen));
    draw_button(MARGIN, y, g.sw - 2 * MARGIN, 58, g.exercise.choice[i], selected);
    y += 66;
  }
  if (g.answered) {
    SetFont(g.font_ui, BLACK);
    DrawString(MARGIN, top + 680, g.last_ok ? "Dobrze. Tapnij, aby iść dalej." : "Jeszcze raz później. Tapnij, aby iść dalej.");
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
  snprintf(line, sizeof(line), "Dobrze: %d    Do powtórki: %d", g.session_right, g.session_wrong);
  SetFont(g.font_ui, BLACK);
  DrawTextRect(MARGIN, top + 120, g.sw - 2 * MARGIN, 60, line, ALIGN_LEFT);
  draw_button(MARGIN, top + 220, g.sw - 2 * MARGIN, 68, "Wróć do paczek", 1);
  draw_button(MARGIN, top + 304, g.sw - 2 * MARGIN, 68, "Powtórz tę paczkę", 0);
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
}

static void start_card(void) {
  g.showing_card = 1;
  g.answered = 0;
  g.screen = SCR_CARD;
}

static void start_quiz(void) {
  int idx = study_item_at_batch(&g.pack, g.batch, g.slot);
  if (idx < 0) {
    g.screen = SCR_DONE;
    persist_pack();
    return;
  }
  study_make_exercise(&g.pack, idx, &g.mix, (unsigned)(g.book_hash + idx * 17 + g.slot), &g.exercise);
  g.answered = 0;
  g.chosen = -1;
  g.screen = SCR_QUIZ;
}

static void advance_slot(void) {
  int next = -1;
  if (!g.retry_pass) {
    next = study_next_in_batch(&g.pack, g.batch, g.slot);
    if (next < 0) {
      next = study_retry_slot(&g.pack, g.batch, -1);
      if (next >= 0) g.retry_pass = 1;
    }
  } else {
    next = study_retry_slot(&g.pack, g.batch, g.slot);
  }
  if (next < 0) {
    g.screen = SCR_DONE;
    persist_pack();
    return;
  }
  g.slot = next;
  start_card();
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
    int *weights[] = { &g.mix.meaning, &g.mix.cloze, &g.mix.phrase, &g.mix.reverse };
    if (hit_button(x, y, MARGIN, top + 230, g.sw - 2 * MARGIN, 68)) {
      *weights[g.pref_step] += 2;
      g.pref_step++;
    } else if (hit_button(x, y, MARGIN, top + 314, g.sw - 2 * MARGIN, 68)) {
      g.pref_step++;
    } else if (hit_button(x, y, MARGIN, top + 420, g.sw - 2 * MARGIN, 68)) {
      pref_default(&g.mix);
      g.pref_done = 1;
      g.screen = SCR_HOME;
    }
    if (g.pref_step >= 4) {
      g.pref_done = 1;
      g.screen = SCR_HOME;
    }
    save_prefs();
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
            g.pref_step = 0;
            g.pref_done = 0;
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
        study_clear_retry(&g.pack, g.batch);
        start_card();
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
      if (study_item_at_batch(&g.pack, g.batch, g.slot) < 0) {
        int next = -1;
        if (!g.retry_pass) {
          next = study_retry_slot(&g.pack, g.batch, -1);
          if (next >= 0) g.retry_pass = 1;
        }
        if (next < 0) {
          g.screen = SCR_DONE;
          persist_pack();
        } else {
          g.slot = next;
          start_card();
        }
      } else {
        start_card();
      }
    } else if (hit_button(x, y, MARGIN, g.sh - FOOT_H - 148, g.sw - 2 * MARGIN, 60)) {
      start_quiz();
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
    int y0 = top + 390;
    for (int i = 0; i < 4; i++) {
      if (hit_button(x, y, MARGIN, y0, g.sw - 2 * MARGIN, 58)) {
        int idx = g.exercise.item_index;
        g.answered = 1;
        g.chosen = i;
        g.last_ok = i == g.exercise.correct;
        if (g.last_ok) {
          g.pack.items[idx].right++;
          g.pack.items[idx].retry = 0;
          g.session_right++;
        } else {
          g.pack.items[idx].wrong++;
          g.pack.items[idx].retry = 1;
          g.session_wrong++;
        }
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
      g.slot = 0;
      g.session_right = 0;
      g.session_wrong = 0;
      g.retry_pass = 0;
      study_clear_retry(&g.pack, g.batch);
      start_card();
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
