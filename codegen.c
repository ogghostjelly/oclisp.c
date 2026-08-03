#include "codegen.h"
#include "bump.h"
#include "common.h"
#include "helper.h"
#include "symbol_table.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>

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
err_t cg_eval(cg_t *cg, bump_t *ally, ast_c_t *out, ast_wl_t *ast)
{
    assert(out != NULL);
    assert(ast != NULL);
    cg->loc = ast->loc;

    switch ((ast_tag_t)(ast->inn->ptr >> 56)) {
    case AST_STRING:
        *out
            = ast_c_create(T_STRING, ast->inn->metadata, (void *)ast->inn->ptr);
        return OK;
    case AST_FN:
        assert(0 && "TODO");
    case AST_NUMBER: {
        type_t type;
        switch ((ast_numtype_t)(ast->inn->ptr & 0xffffffffffffff)) {
        case AST_NT_UINT:
            type = T_UINT;
            break;
        case AST_NT_SINT:
            type = T_SINT;
            break;
        case AST_NT_REAL:
            type = T_REAL;
            break;
        }
        *out = (ast_c_t){type, ast->inn->ptr, ast->inn->metadata};
        return OK;
    }
    case AST_SYMBOL: {
        char *ptr = (char *)(ast->inn->ptr & 0xffffffffffffff);
        size_t len = ast->inn->metadata;
        ast_c_t *val = symtbl_get(cg->sym, ptr, len);
        if (val == NULL) return ERR_SYMBOL_NOT_FOUND;
        *out = *val;
        return OK;
    }
    case AST_LIST_NODE: {
        ast_wl_t *next_wl = (ast_wl_t *)(ast->inn->ptr & 0xffffffffffffff);
        ast_wl_t *value_wl = (ast_wl_t *)ast->inn->metadata;

        assert(value_wl != NULL);
        ast_c_t value_c;
        err_t err = cg_eval(cg, ally, &value_c, value_wl);
        if (err != OK) return err;

        ast_c_t next_c;
        if (next_wl != NULL) {
            err = cg_eval(cg, ally, &next_c, next_wl);
            if (err != OK) return err;
        }

        ast_c_t *v_ptr = bump_malloc(ally, sizeof(ast_c_t));
        *v_ptr = value_c;
        ast_c_t *n_ptr
            = next_wl != NULL ? bump_malloc(ally, sizeof(ast_c_t)) : NULL;
        if (next_wl != NULL) *n_ptr = next_c;

        *out = (ast_c_t){
            T_LIST_NODE,
            ((uintptr_t)AST_LIST_NODE << 56) | (uintptr_t)n_ptr,
            (uintptr_t)v_ptr,
        };
        return OK;
    }
    case AST_LIST: {
        ast_wl_t *head = (ast_wl_t *)(ast->inn->ptr & 0xffffffffffffff);
        size_t len = ast->inn->metadata;
        if (head == NULL) return OK;
        ast_wl_t *fst_wl = (ast_wl_t *)head->inn->metadata;
        ast_wl_t *rest_wl = (ast_wl_t *)(head->inn->ptr & 0xffffffffffffff);
        size_t restlen = len - 1;

        ast_c_t fst_c;
        err_t err = cg_eval(cg, ally, &fst_c, fst_wl);
        if (err != OK) return err;

        if ((type_t)fst_c.type != T_BUILTIN_FN) {
            return ERR_NOT_APPLICABLE;
        }

        ast_c_t rest_c;
        err = cg_eval(cg, ally, &rest_c, rest_wl);
        if (err != OK) return err;

        //*out = FunctionCallAst(name, params);
        assert(0 && "TODO");

        // TODO:  type-check
        /*userfn_t fn = (void *)(fst_c.ptr & 0xffffffffffffff);

        uint8_t flags = (fst_c.metadata >> 56);
        bool is_macro = flags & 0b1;
        ast_c_t *rest_head = NULL;
        if (!is_macro && rest_wl != NULL) {
            ast_c_t rest_c;
            err = cg_eval(cg, ally, &rest_c, rest_wl);
            if (err != OK) return err;
            rest_head = bump_malloc(ally, sizeof(ast_c_t));
            *rest_head = rest_c;
        }

        ast_c_t *ret = bump_malloc(ally, sizeof(ast_c_t));
        ast_c_t params = {
            0,
            ((uintptr_t)AST_LIST << 56) | (uintptr_t)rest_head,
            restlen,
        };
        err = fn(cg, ally, ret, params);
        if (err != OK) return err;

        *out = *ret;*/
        return OK;
    }
    case AST_COMPOUND: {
        cg->loc = ast->loc;
        ast_wl_t *head_wl = (ast_wl_t *)(ast->inn->ptr & 0xffffffffffffff);
        if (head_wl == NULL) return OK;
        ast_c_t head_c;
        err_t err = cg_eval(cg, ally, &head_c, head_wl);
        if (err != OK) return err;
        ast_c_t *h_ptr = bump_malloc(ally, sizeof(ast_c_t));
        *h_ptr = head_c;
        *out = (ast_c_t){
            T_COMPOUND,
            ((uintptr_t)AST_COMPOUND << 56) | (uintptr_t)h_ptr,
            ast->inn->metadata,
        };
        return OK;
    }
    }
}
