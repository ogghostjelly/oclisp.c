// A string interner using a word-trie hashtable.

#ifndef H_INTERN
#define H_INTERN
#include "bump.h"
#include <stddef.h>
#include <stdint.h>

typedef struct Interner {
    char *value;
    struct Interner *buckets;
} intern_t;

intern_t intern_create(bump_t *ally);

char *intern_insert(intern_t *intern, bump_t *ally, char *key, size_t len);

#endif // H_INTERN