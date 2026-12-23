#include "epub.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zip.h>
#include <libxml/parser.h>
#include <libxml/tree.h>

static void set_err(char *err, int cap, const char *msg) {
  if (err && cap > 0) snprintf(err, (size_t)cap, "%s", msg);
}

static char *xstrdup(const char *s) {
  size_t n = strlen(s ? s : "");
  char *out = (char *)malloc(n + 1);
  if (!out) return NULL;
  memcpy(out, s ? s : "", n + 1);
  return out;
}

static char *zip_read(zip_t *za, const char *name, size_t *out_size) {
  if (out_size) *out_size = 0;
  struct zip_stat st;
  if (!za || !name || zip_stat(za, name, 0, &st) != 0) return NULL;
  zip_file_t *zf = zip_fopen(za, name, 0);
  if (!zf) return NULL;
  char *buf = (char *)malloc((size_t)st.size + 1);
  if (!buf) {
    zip_fclose(zf);
    return NULL;
  }
  zip_int64_t got = zip_fread(zf, buf, st.size);
  zip_fclose(zf);
  if (got < 0) {
    free(buf);
    return NULL;
  }
  buf[got] = '\0';
  if (out_size) *out_size = (size_t)got;
  return buf;
}

static void dirname_copy(const char *path, char *out, size_t cap) {
  snprintf(out, cap, "%s", path ? path : "");
  char *slash = strrchr(out, '/');
  if (slash) *slash = '\0';
  else out[0] = '\0';
}

static void resolve_href(const char *base, const char *href, char *out, size_t cap) {
  char joined[1024];
  const char *hash = href ? strchr(href, '#') : NULL;
  size_t hlen = href ? (hash ? (size_t)(hash - href) : strlen(href)) : 0;
  char clean[512];
  if (hlen >= sizeof(clean)) hlen = sizeof(clean) - 1;
  memcpy(clean, href ? href : "", hlen);
  clean[hlen] = '\0';
  if (clean[0] == '/') snprintf(joined, sizeof(joined), "%s", clean + 1);
  else if (base && base[0]) snprintf(joined, sizeof(joined), "%s/%s", base, clean);
  else snprintf(joined, sizeof(joined), "%s", clean);

  char parts[32][128];
  int n = 0;
  char *save = NULL;
  for (char *tok = strtok_r(joined, "/", &save); tok && n < 32; tok = strtok_r(NULL, "/", &save)) {
    if (strcmp(tok, ".") == 0 || tok[0] == '\0') continue;
    if (strcmp(tok, "..") == 0) {
      if (n > 0) n--;
      continue;
    }
    snprintf(parts[n++], sizeof(parts[0]), "%s", tok);
  }
  out[0] = '\0';
  size_t used = 0;
  for (int i = 0; i < n; i++) {
    int wrote = snprintf(out + used, cap > used ? cap - used : 0, "%s%s", i ? "/" : "", parts[i]);
    if (wrote < 0 || (size_t)wrote >= (cap > used ? cap - used : 0)) break;
    used += (size_t)wrote;
  }
}

static xmlNode *find_child(xmlNode *node, const char *name) {
  for (xmlNode *cur = node; cur; cur = cur->next) {
    if (cur->type == XML_ELEMENT_NODE && xmlStrcasecmp(cur->name, (const xmlChar *)name) == 0) return cur;
    xmlNode *hit = find_child(cur->children, name);
    if (hit) return hit;
  }
  return NULL;
}

static void append_text(char **buf, size_t *len, size_t *cap, const char *text) {
  size_t n = strlen(text);
  if (*len + n + 2 > *cap) {
    size_t ncap = *cap ? *cap * 2 : 256;
    while (ncap < *len + n + 2) ncap *= 2;
    char *grown = (char *)realloc(*buf, ncap);
    if (!grown) return;
    *buf = grown;
    *cap = ncap;
  }
  memcpy(*buf + *len, text, n);
  *len += n;
  (*buf)[*len] = '\0';
}

static void collect_text(xmlNode *node, char **buf, size_t *len, size_t *cap) {
  for (xmlNode *cur = node; cur; cur = cur->next) {
    if (cur->type == XML_TEXT_NODE || cur->type == XML_CDATA_SECTION_NODE) {
      append_text(buf, len, cap, (const char *)cur->content);
    } else if (cur->type == XML_ELEMENT_NODE) {
      if (xmlStrcasecmp(cur->name, (const xmlChar *)"br") == 0) append_text(buf, len, cap, " ");
      collect_text(cur->children, buf, len, cap);
    }
  }
}

static char *normalize_space(const char *text) {
  size_t n = strlen(text ? text : "");
  char *out = (char *)malloc(n + 1);
  if (!out) return NULL;
  size_t o = 0;
  int space = 1;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)text[i];
    if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
      if (!space) out[o++] = ' ';
      space = 1;
    } else {
      out[o++] = (char)c;
      space = 0;
    }
  }
  if (o && out[o - 1] == ' ') o--;
  out[o] = '\0';
  return out;
}

static int add_block(Chapter *chapter, int heading, const char *text) {
  char *norm = normalize_space(text);
  if (!norm || !norm[0]) {
    free(norm);
    return 1;
  }
  Block *grown = (Block *)realloc(chapter->blocks, sizeof(Block) * (size_t)(chapter->count + 1));
  if (!grown) {
    free(norm);
    return 0;
  }
  chapter->blocks = grown;
  Block *block = &chapter->blocks[chapter->count++];
  memset(block, 0, sizeof(*block));
  block->heading = heading;
  block->pieces = (Piece *)calloc(1, sizeof(Piece));
  if (!block->pieces) {
    free(norm);
    return 0;
  }
  block->pieces[0].text = norm;
  block->count = 1;
  return 1;
}

static int is_block_name(const char *name) {
  return strcasecmp(name, "p") == 0 || strcasecmp(name, "li") == 0 || strcasecmp(name, "blockquote") == 0 ||
         strcasecmp(name, "h1") == 0 || strcasecmp(name, "h2") == 0 || strcasecmp(name, "h3") == 0 ||
         strcasecmp(name, "h4") == 0;
}

static int has_block_child(xmlNode *node) {
  for (xmlNode *cur = node; cur; cur = cur->next) {
    if (cur->type == XML_ELEMENT_NODE && is_block_name((const char *)cur->name)) return 1;
    if (cur->children && has_block_child(cur->children)) return 1;
  }
  return 0;
}

static void walk_blocks(xmlNode *node, Chapter *chapter) {
  for (xmlNode *cur = node; cur; cur = cur->next) {
    if (cur->type != XML_ELEMENT_NODE) continue;
    const char *name = (const char *)cur->name;
    int heading = strcasecmp(name, "h1") == 0 || strcasecmp(name, "h2") == 0 ||
                  strcasecmp(name, "h3") == 0 || strcasecmp(name, "h4") == 0;
    int para = strcasecmp(name, "p") == 0 || strcasecmp(name, "li") == 0 || strcasecmp(name, "blockquote") == 0;
    int loose = (strcasecmp(name, "div") == 0 || strcasecmp(name, "section") == 0) && !has_block_child(cur->children);
    if (heading || para || loose) {
      char *buf = NULL;
      size_t len = 0, cap = 0;
      collect_text(cur->children, &buf, &len, &cap);
      if (buf) add_block(chapter, heading, buf);
      free(buf);
    } else {
      walk_blocks(cur->children, chapter);
    }
  }
}

static int load_chapter(zip_t *za, const char *path, Chapter *chapter) {
  size_t sz = 0;
  char *html = zip_read(za, path, &sz);
  if (!html) return 0;
  xmlDoc *doc = xmlReadMemory(html, (int)sz, path, NULL, XML_PARSE_RECOVER | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
  free(html);
  if (!doc) return 0;
  xmlNode *root = xmlDocGetRootElement(doc);
  xmlNode *body = find_child(root, "body");
  walk_blocks(body ? body->children : (root ? root->children : NULL), chapter);
  if (chapter->count == 0 && root) {
    char *buf = NULL;
    size_t len = 0, cap = 0;
    collect_text(root, &buf, &len, &cap);
    if (buf) add_block(chapter, 0, buf);
    free(buf);
  }
  xmlFreeDoc(doc);
  if (chapter->count > 0) {
    for (int i = 0; i < chapter->count; i++) {
      if (chapter->blocks[i].heading && chapter->blocks[i].pieces[0].text) {
        chapter->title = xstrdup(chapter->blocks[i].pieces[0].text);
        break;
      }
    }
  }
  return chapter->count > 0;
}

static int epub_load_zip(zip_t *za, Book *book, char *err, int err_cap);

int epub_load(const char *path, Book *book, char *err, int err_cap) {
  memset(book, 0, sizeof(*book));
  int zerr = 0;
  zip_t *za = zip_open(path, ZIP_RDONLY, &zerr);
  if (!za) {
    set_err(err, err_cap, "Nie udało się otworzyć pliku EPUB.");
    return 0;
  }
  int ok = epub_load_zip(za, book, err, err_cap);
  zip_close(za);
  return ok;
}

int epub_load_mem(const unsigned char *data, size_t size, Book *book, char *err, int err_cap) {
  memset(book, 0, sizeof(*book));
  zip_error_t zerr;
  zip_error_init(&zerr);
  zip_source_t *src = zip_source_buffer_create(data, (zip_uint64_t)size, 0, &zerr);
  if (!src) {
    zip_error_fini(&zerr);
    set_err(err, err_cap, "Nie udało się otworzyć pliku EPUB.");
    return 0;
  }
  zip_t *za = zip_open_from_source(src, ZIP_RDONLY, &zerr);
  if (!za) {
    zip_source_free(src);
    zip_error_fini(&zerr);
    set_err(err, err_cap, "Nie udało się otworzyć pliku EPUB.");
    return 0;
  }
  zip_error_fini(&zerr);
  int ok = epub_load_zip(za, book, err, err_cap);
  zip_close(za);
  return ok;
}

static int epub_load_zip(zip_t *za, Book *book, char *err, int err_cap) {
  memset(book, 0, sizeof(*book));
  struct zip_stat drm;
  if (zip_stat(za, "META-INF/encryption.xml", 0, &drm) == 0 ||
      zip_stat(za, "META-INF/rights.xml", 0, &drm) == 0) {
    set_err(err, err_cap, "Ta książka jest zabezpieczona DRM.");
    return 0;
  }
  size_t csz = 0;
  char *container = zip_read(za, "META-INF/container.xml", &csz);
  if (!container) {
    set_err(err, err_cap, "Brak pliku container.xml.");
    return 0;
  }
  xmlDoc *cdoc = xmlReadMemory(container, (int)csz, "container.xml", NULL, XML_PARSE_RECOVER | XML_PARSE_NOERROR);
  free(container);
  if (!cdoc) {
    set_err(err, err_cap, "Uszkodzony container.xml.");
    return 0;
  }
  xmlNode *rootfile = find_child(xmlDocGetRootElement(cdoc), "rootfile");
  xmlChar *opf = rootfile ? xmlGetProp(rootfile, (const xmlChar *)"full-path") : NULL;
  xmlFreeDoc(cdoc);
  if (!opf) {
    set_err(err, err_cap, "Nie znaleziono zawartości książki.");
    return 0;
  }
  char opf_path[512], opf_dir[512];
  snprintf(opf_path, sizeof(opf_path), "%s", (const char *)opf);
  xmlFree(opf);
  dirname_copy(opf_path, opf_dir, sizeof(opf_dir));

  size_t osz = 0;
  char *opf_xml = zip_read(za, opf_path, &osz);
  if (!opf_xml) {
    set_err(err, err_cap, "Nie znaleziono pliku OPF.");
    return 0;
  }
  xmlDoc *odoc = xmlReadMemory(opf_xml, (int)osz, opf_path, NULL, XML_PARSE_RECOVER | XML_PARSE_NOERROR);
  free(opf_xml);
  if (!odoc) {
    set_err(err, err_cap, "Uszkodzony plik OPF.");
    return 0;
  }
  xmlNode *oroot = xmlDocGetRootElement(odoc);
  xmlNode *title_node = find_child(oroot, "title");
  if (title_node) {
    xmlChar *title = xmlNodeGetContent(title_node);
    if (title) {
      book->title = xstrdup((const char *)title);
      xmlFree(title);
    }
  }
  if (!book->title) book->title = xstrdup("Bez tytułu");

  typedef struct { char id[128]; char href[512]; } Item;
  Item *items = (Item *)calloc(512, sizeof(Item));
  int item_n = 0;
  xmlNode *manifest = find_child(oroot, "manifest");
  for (xmlNode *cur = manifest ? manifest->children : NULL; cur; cur = cur->next) {
    if (cur->type != XML_ELEMENT_NODE || xmlStrcasecmp(cur->name, (const xmlChar *)"item") != 0) continue;
    if (item_n >= 512) break;
    xmlChar *id = xmlGetProp(cur, (const xmlChar *)"id");
    xmlChar *href = xmlGetProp(cur, (const xmlChar *)"href");
    if (id && href) {
      snprintf(items[item_n].id, sizeof(items[item_n].id), "%s", (const char *)id);
      resolve_href(opf_dir, (const char *)href, items[item_n].href, sizeof(items[item_n].href));
      item_n++;
    }
    if (id) xmlFree(id);
    if (href) xmlFree(href);
  }

  xmlNode *spine = find_child(oroot, "spine");
  for (xmlNode *cur = spine ? spine->children : NULL; cur; cur = cur->next) {
    if (cur->type != XML_ELEMENT_NODE || xmlStrcasecmp(cur->name, (const xmlChar *)"itemref") != 0) continue;
    xmlChar *idref = xmlGetProp(cur, (const xmlChar *)"idref");
    if (!idref) continue;
    const char *href = NULL;
    for (int i = 0; i < item_n; i++) {
      if (strcmp(items[i].id, (const char *)idref) == 0) href = items[i].href;
    }
    xmlFree(idref);
    if (!href) continue;
    Chapter chapter;
    memset(&chapter, 0, sizeof(chapter));
    if (!load_chapter(za, href, &chapter)) continue;
    if (!chapter.title) {
      char label[32];
      snprintf(label, sizeof(label), "Dział %d", book->count + 1);
      chapter.title = xstrdup(label);
    }
    Chapter *grown = (Chapter *)realloc(book->chapters, sizeof(Chapter) * (size_t)(book->count + 1));
    if (!grown) {
      xmlFreeDoc(odoc);
      free(items);
      set_err(err, err_cap, "Brak pamięci.");
      return 0;
    }
    book->chapters = grown;
    book->chapters[book->count++] = chapter;
  }

  xmlFreeDoc(odoc);
  free(items);
  if (book->count == 0) {
    set_err(err, err_cap, "Książka nie zawiera tekstu do czytania.");
    return 0;
  }
  return 1;
}
