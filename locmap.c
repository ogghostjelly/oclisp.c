#include "locmap.h"
#include "bump.h"
#include <stdlib.h>
#include <string.h>

locmap_t locmap_create() { return (locmap_t){0}; }

void *tryget(bump_t *ally, void **elem, size_t size)
{
    if (*elem == NULL) {
        *elem = bump_malloc(ally, size);
        memset(*elem, 0, size);
    }
    return *elem;
}

loc_t *locmap_get(bump_t *ally, locmap_t *map, ast_t *key)
{
    size_t k = (size_t)key;
    loc_t *****m1 = tryget(ally, (void **)&map->next, 512);
    loc_t ****m2 = tryget(ally, (void **)&m1[k & (0x1ffl << 12)], 512);
    loc_t ***m3 = tryget(ally, (void **)&m2[k & (0x1ffl << 21)], 512);
    loc_t **m4 = tryget(ally, (void **)&m3[k & (0x1ffl << 30)], 512);
    loc_t *off = tryget(ally, (void **)&m4[k & (0x1ffl << 39)], 4096);
    return &off[k & 0xfff];
}
