#ifndef H_HELPER
#define H_HELPER
#include "bump.h"
#include "codegen.h"
#include "common.h"
#include "symbol_table.h"

// *out is uninitialized
// params is a T_LIST
typedef err_t (*userfn_t)(cg_t *cg,
                          bump_t *ally,
                          ast_wol_t *out,
                          ast_wol_t params);

void symtbl_insert_fn(bump_t *ally,
                      symtbl_t *tbl,
                      const char *key,
                      userfn_t fn);

ast_wol_t ast_wol_create(type_t tag, uint64_t md, void *ptr);

ast_wl_t
ast_wl_create(bump_t *ally, loc_t loc, type_t tag, uint64_t md, void *ptr);

#ifdef H_HELPER_IMPL

void symtbl_insert_fn(bump_t *ally, symtbl_t *tbl, const char *key, userfn_t fn)
{
    ast_wol_t *value = bump_malloc(ally, sizeof(ast_wol_t));
    *value = ast_wol_create(T_FN, 0, fn);
    symtbl_insert(tbl, key, strlen(key), value);
}

ast_wol_t ast_wol_create(type_t tag, uint64_t md, void *ptr)
{
    return (ast_wol_t){
        (uintptr_t)ptr & ~(0xfful << 56) | ((uintptr_t)tag << 56),
        md,
    };
}

ast_wl_t
ast_wl_create(bump_t *ally, loc_t loc, type_t tag, uint64_t md, void *ptr)
{
    ast_wol_t *ast = (ast_wol_t *)bump_malloc(ally, sizeof(ast_wol_t));
    *ast = ast_wol_create(tag, md, ptr);
    return (ast_wl_t){ast, loc};
}

#endif
#endif // H_HELPER