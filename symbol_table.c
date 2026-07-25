#include "symbol_table.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t murmur3(const char *key, const size_t len, uint32_t seed);

typedef struct SymbolTableBucket {
    const char *key;
    size_t klen;
    ast_wol_t *value;
} symtbl_bucket_t;

symtbl_t symtbl_create(size_t cap_exp, uint32_t seed)
{
    symtbl_bucket_t *buckets = calloc(1 << cap_exp, sizeof(symtbl_bucket_t));
    return (symtbl_t){seed, cap_exp, buckets};
}

static inline uint32_t
symtbl_hashidx(symtbl_t *tbl, const char *key, size_t len)
{
    uint32_t hash = murmur3(key, len, tbl->seed);
    // hash % 2**cap_exp
    uint32_t idx = hash & ((1 << tbl->cap_exp) - 1);
    return idx;
}

bool slicecmp(const char *a, size_t alen, const char *b, size_t blen)
{
    if (alen != blen) return false;
    for (int i = 0; i < alen; i++) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

void symtbl_insert(symtbl_t *tbl, const char *key, size_t len, ast_wol_t *value)
{
retry: {
    uint32_t idx = symtbl_hashidx(tbl, key, len);
    symtbl_bucket_t *buck = &tbl->buckets[idx];

    if (buck->key == NULL || slicecmp(buck->key, buck->klen, key, len)) {
        *buck = (symtbl_bucket_t){key, len, value};
    } else {
        symtbl_t new = symtbl_create(tbl->cap_exp + 1, tbl->seed);

        for (int i = 0; i < (1 << tbl->cap_exp); i++) {
            if (tbl->buckets[i].key != NULL) {
                symtbl_insert(&new, tbl->buckets[i].key, tbl->buckets[i].klen,
                              tbl->buckets[i].value);
            }
        }

        symtbl_free(tbl);
        *tbl = new;
        goto retry;
    }
}
}

ast_wol_t *symtbl_get(symtbl_t *tbl, char *key, size_t len)
{
    uint32_t idx = symtbl_hashidx(tbl, key, len);
    symtbl_bucket_t *buck = &tbl->buckets[idx];
    if (!slicecmp(buck->key, buck->klen, key, len)) {
        return NULL;
    }
    return buck->value;
}

void symtbl_free(symtbl_t *tbl) { free(tbl->buckets); }

/// Bit-wise rotate `v` to the left by `r`
static inline uint32_t rol(uint32_t v, uint32_t r)
{
    return (v << r) | (v >> (32 - r));
}

static inline uint32_t murmur3_mix(uint32_t k)
{
    k *= 0xcc9e2d51;
    k = rol(k, 15);
    k *= 0x1b873593;
    return k;
}

uint32_t murmur3(const char *key, const size_t len, uint32_t seed)
{
    uint32_t hash = seed;

    size_t left = len % 4;
    const char *end = key + (len - left);

    // Digest 32-bit chunks of data
    for (const char *ptr = key; ptr != end; ptr += 4) {
        hash ^= murmur3_mix(*(uint32_t *)ptr);
        hash = rol(hash, 13);
        hash = (hash * 5) + 0xe6546b64;
    }

    // Digest the last chunk
    uint32_t k = 0;
    for (size_t i = left; i; i--) {
        k <<= 8;
        k |= key[i - 1];
    }
    hash ^= murmur3_mix(k);

    // Finalize
    hash ^= len;
    hash ^= hash >> 16;
    hash *= 0x85ebca6b;
    hash ^= hash >> 13;
    hash *= 0xc2b2ae35;
    hash ^= hash >> 16;

    return hash;
}