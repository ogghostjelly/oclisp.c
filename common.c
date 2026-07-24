#include "common.h"

ast_wol_t ast_wol_create(type_t tag, uint64_t md, void *ptr)
{
    return (ast_wol_t){
        (size_t)ptr & ~(0xfful << 56) | ((size_t)tag << 56),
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