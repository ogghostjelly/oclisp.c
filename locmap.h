// A map of ast_t* to loc_t. Find the line/column of any AST node.
// Implemented as a trie where ast pointers map to locations.
// It's structured exactly like the x86-64 page table with 12-bit
// page offset and four 9-bit indexes per pointer.
#ifndef H_LOCMAP
#define H_LOCMAP
#include "bump.h"
#include "common.h"

typedef struct LocationMap {
    // Four levels of 512 byte arrays and then ending in a 4KB offset array.
    // Five arrays in total so five '*'.
    loc_t *****next;
} locmap_t;

locmap_t locmap_create();

loc_t *locmap_get(bump_t *ally, locmap_t *map, ast_t *key);

locmap_t locmap_free(locmap_t *map);

#endif // H_LOCMAP