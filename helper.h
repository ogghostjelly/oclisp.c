#ifndef H_HELPER
#define H_HELPER
#include "bump.h"
#include "codegen.h"
#include "common.h"
#include "intern.h"
#include "symbol_table.h"
#include <string.h>

// *out is uninitialized
// params is a T_LIST
typedef err_t (*userfn_t)(cg_t *cg, bump_t *ally, ast_c_t *out, ast_c_t params);

void symtbl_insert_fn(bump_t *ally,
                      symtbl_t *tbl,
                      const char *key,
                      userfn_t fn);

ast_wol_t ast_wol_create(ast_tag_t tag, uint64_t md, void *ptr);

ast_wl_t
ast_wl_create(bump_t *ally, loc_t loc, ast_tag_t tag, uint64_t md, void *ptr);

ast_c_t ast_c_create(type_t type, uint64_t md, void *ptr);

ast_wl_t *
ast_wl_create_sym(bump_t *ally, intern_t *intern, loc_t loc, const char *key);

void ast_list_cons(bump_t *ally, ast_wl_t *value, ast_wol_t *list);

#ifdef H_HELPER_IMPL

void symtbl_insert_fn(bump_t *ally, symtbl_t *tbl, const char *key, userfn_t fn)
{
    ast_c_t *value = bump_malloc(ally, sizeof(ast_c_t));
    *value = (ast_c_t){T_BUILTIN_FN, (uintptr_t)(void *)fn, 0};
    symtbl_insert(tbl, key, strlen(key), value);
}

ast_wol_t ast_wol_create(ast_tag_t tag, uint64_t md, void *ptr)
{
    return (ast_wol_t){
        (uintptr_t)ptr & ~(0xfful << 56) | ((uintptr_t)tag << 56),
        md,
    };
}

ast_wl_t
ast_wl_create(bump_t *ally, loc_t loc, ast_tag_t tag, uint64_t md, void *ptr)
{
    ast_wol_t *ast = (ast_wol_t *)bump_malloc(ally, sizeof(ast_wol_t));
    *ast = ast_wol_create(tag, md, ptr);
    return (ast_wl_t){ast, loc};
}

ast_c_t ast_c_create(type_t type, uint64_t md, void *ptr)
{
    return (ast_c_t){
        type,
        (uintptr_t)ptr,
        md,
    };
}

ast_wl_t *
ast_wl_create_sym(bump_t *ally, intern_t *intern, loc_t loc, const char *key)
{
    size_t keylen = strlen(key);
    ast_wol_t *sym_wol = intern_insert(intern, ally, key, keylen);
    ast_wl_t *sym_wl = (ast_wl_t *)bump_malloc(ally, sizeof(ast_wl_t));
    *sym_wl = (ast_wl_t){sym_wol, loc};
    return sym_wl;
}

void ast_list_cons(bump_t *ally, ast_wl_t *value, ast_wol_t *list)
{
    assert((ast_tag_t)(list->ptr >> 56) == AST_LIST);
    ast_wl_t *old_head = (ast_wl_t *)(list->ptr & 0xffffffffffffff);
    ast_wl_t *new_head = (ast_wl_t *)bump_malloc(ally, sizeof(ast_wl_t));
    *new_head = ast_wl_create(ally, old_head->loc, AST_LIST_NODE,
                              (uintptr_t)value, old_head);
    *list = ast_wol_create(AST_LIST, list->metadata + 1, new_head);
}

#endif
#endif // H_HELPER