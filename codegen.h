#ifndef H_CODEGEN
#define H_CODEGEN
#include "bump.h"
#include "common.h"
#include "symbol_table.h"

typedef struct Codegen {
    loc_t loc;
    symtbl_t sym;
} cg_t;

cg_t cg_create(symtbl_t symtbl);

err_t cg_eval(cg_t *cg, bump_t *ally, ast_wl_t **out);

#endif // H_CODEGEN