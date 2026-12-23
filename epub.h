#ifndef BOOK_VOCAB_EPUB_H
#define BOOK_VOCAB_EPUB_H

#include "analyze.h"
#include <stddef.h>

/* Parse a DRM-free EPUB into chapter blocks. Returns 1 on success. */
int epub_load(const char *path, Book *book, char *err, int err_cap);
int epub_load_mem(const unsigned char *data, size_t size, Book *book, char *err, int err_cap);

#endif
