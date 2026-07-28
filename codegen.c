#include "codegen.h"
#include "bump.h"
#include "common.h"
#include "helper.h"
#include "symbol_table.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>

err_t cg_eval_seq(cg_t *cg, bump_t *ally, ast_wl_t **out, ast_type_t type);

cg_t cg_create(symtbl_t *symtbl, intern_t *intern)
{
    return (cg_t){
        false,
        {0, 0},
        symtbl,
        intern,
    };
}

// transform ast to its evaluated form.
err_t cg_eval(cg_t *cg, bump_t *ally, ast_wl_t **out)
{
    assert(out != NULL);
    assert(*out != NULL);
    ast_wl_t *ast = *out;
    cg->loc = ast->loc;

    switch ((ast_type_t)(ast->inn->ptr >> 56)) {
    case AST_STRING:
    case AST_FN:
    case AST_NUMBER:
        *out = ast;
        return OK;
    case AST_SYMBOL: {
        char *ptr = (char *)(ast->inn->ptr & 0xffffffffffffff);
        size_t len = ast->inn->metadata;
        ast_wol_t *val = symtbl_get(cg->sym, ptr, len);
        if (val == NULL) return ERR_SYMBOL_NOT_FOUND;
        *out = bump_malloc(ally, sizeof(ast_wl_t));
        **out = (ast_wl_t){val, ast->loc};
        return OK;
    }
    case AST_LIST_NODE: {
        ast_wl_t *next = (ast_wl_t *)(ast->inn->ptr & 0xffffffffffffff);
        ast_wl_t *value = (ast_wl_t *)ast->inn->metadata;

        assert(value != NULL);
        err_t err = cg_eval(cg, ally, &value);
        if (err != OK) return err;

        if (next != NULL) {
            err = cg_eval(cg, ally, &next);
            if (err != OK) return err;
        }

        *out = bump_malloc(ally, sizeof(ast_wl_t));
        **out = ast_wl_create(ally, ast->loc, AST_LIST_NODE, (uintptr_t)value,
                              next);
        return OK;
    }
    case AST_LIST: {
        ast_wl_t *head = (ast_wl_t *)(ast->inn->ptr & 0xffffffffffffff);
        size_t len = ast->inn->metadata;
        if (head == NULL) return OK;
        ast_wl_t *fst = (ast_wl_t *)head->inn->metadata;
        ast_wl_t *rest = (ast_wl_t *)(head->inn->ptr & 0xffffffffffffff);
        size_t restlen = len - 1;

        err_t err = cg_eval(cg, ally, &fst);
        if (err != OK) return err;

        if ((ast_type_t)(fst->inn->ptr >> 56) != AST_FN) {
            return ERR_NOT_APPLICABLE;
        }

        uint8_t flags = (fst->inn->metadata >> 56);

        userfn_t fn = (void *)(fst->inn->ptr & 0xffffffffffffff);

        bool is_macro = flags & 0b1;
        if (!is_macro && rest != NULL) {
            err_t err = cg_eval(cg, ally, &rest);
            if (err != OK) return err;
        }

        ast_wol_t *ret = bump_malloc(ally, sizeof(ast_wol_t));
        ast_wol_t params = ast_wol_create(AST_LIST, restlen, rest);
        err = fn(cg, ally, ret, params);
        if (err != OK) return err;

        *out = bump_malloc(ally, sizeof(ast_wl_t));
        **out = (ast_wl_t){ret, ast->loc};

        return OK;
    }
    case AST_COMPOUND: {
        ast_wl_t *ast = *out;
        cg->loc = ast->loc;
        ast_wl_t *head = (ast_wl_t *)(ast->inn->ptr & 0xffffffffffffff);
        if (head == NULL) return OK;
        err_t err = cg_eval(cg, ally, &head);
        if (err != OK) return err;
        *out = bump_malloc(ally, sizeof(ast_wl_t));
        **out = ast_wl_create(ally, ast->loc, AST_COMPOUND, ast->inn->metadata,
                              head);
        return OK;
    }
    }
}
