#include "intern.h"
#include "bump.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const size_t INTERN_CAPACITY = 256;

intern_t intern_create(bump_t *ally)
{
    return (intern_t){
        NULL,
        bump_calloc(ally, INTERN_CAPACITY, sizeof(intern_t)),
    };
}

char *intern_insert(intern_t *intern, bump_t *ally, char *key, size_t len)
{
    for (int i = 0; i < len; i++) {
        if (intern->buckets == NULL) *intern = intern_create(ally);
        intern_t *buck = &intern->buckets[key[i]];
        intern = buck;
    }

    if (intern->value == NULL) {
        char *k = bump_malloc(ally, len + 1);
        memcpy(k, key, len);
        k[len] = '\0';
        intern->value = k;
    }

    return intern->value;
}
