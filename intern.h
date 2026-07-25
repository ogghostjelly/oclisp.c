// A string interner using a word-trie hashtable.

#ifndef H_INTERN
#define H_INTERN
#include "bump.h"
#include "common.h"
#include <stddef.h>
#include <stdint.h>

typedef struct Interner {
    ast_wol_t *value;
    struct Interner *buckets;
} intern_t;

intern_t intern_create(bump_t *ally);

ast_wol_t *
intern_insert(intern_t *intern, bump_t *ally, const char *key, size_t len);

#endif // H_INTERN