#ifndef H_SYMBOL_TABLE
#define H_SYMBOL_TABLE
#include "common.h"
#include <stddef.h>
#include <stdint.h>

struct SymbolTableBucket;

typedef struct SymbolTable {
    uint32_t seed;
    size_t cap_exp;
    struct SymbolTableBucket *buckets;
} symtbl_t;

symtbl_t symtbl_create(size_t cap_exp, uint32_t seed);

void symtbl_insert(symtbl_t *tbl,
                   const char *key,
                   size_t len,
                   ast_wol_t *value);

ast_wol_t *symtbl_get(symtbl_t *tbl, char *key, size_t len);

void symtbl_free(symtbl_t *tbl);

#endif // H_SYMBOL_TABLE