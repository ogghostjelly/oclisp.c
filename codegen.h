#ifndef H_CODEGEN
#define H_CODEGEN
#include "bump.h"
#include "common.h"
#include "intern.h"
#include "symbol_table.h"
#include <stdbool.h>

typedef struct Codegen {
    bool comptime;
    loc_t loc;
    symtbl_t *sym;
    intern_t *intern;
} cg_t;

cg_t cg_create(symtbl_t *symtbl, intern_t *intern);

err_t cg_eval(cg_t *cg, bump_t *ally, ast_c_t *out, ast_wl_t *ast);

#endif // H_CODEGEN