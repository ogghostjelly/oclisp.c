#include "codegen.h"
#include "bump.h"
#include "common.h"
#include "parse.h"
#include "symbol_table.h"
#include <assert.h>
#include <stdio.h>

uint32_t murmur3(const char *key, const size_t len, uint32_t seed);

err_t cg_eval_seq(cg_t *cg, bump_t *ally, ast_t **out);

cg_t cg_create(symtbl_t symtbl) { return (cg_t){{0, 0}, symtbl}; }

// transform ast to its evaluated form.
err_t cg_eval(cg_t *cg, bump_t *ally, ast_t **out)
{
    assert(out != NULL);
    assert(*out != NULL);
    ast_t *ast = *out;
    cg->loc = ast->loc;

    switch ((type_t)(ast->ptr >> 56)) {
    case T_NUMBER:
    case T_STRING:
    case T_FN:
        *out = ast;
        return OK;
    case T_SYMBOL: {
        char *ptr = (char *)(ast->ptr & 0xffffffffffffff);
        size_t len = ast->metadata;
        ast = symtbl_get(&cg->sym, ptr, len);
        if (ast == NULL) return ERR_SYMBOL_NOT_FOUND;
        *out = ast;
        return OK;
    }
    case T_LIST_NODE: {
        ast_t *next = (ast_t *)(ast->ptr & 0xffffffffffffff);
        ast_t *value = (ast_t *)ast->metadata;

        assert(value != NULL);
        err_t err = cg_eval(cg, ally, &value);
        if (err != OK) return err;

        if (next != NULL) {
            err = cg_eval(cg, ally, &next);
            if (err != OK) return err;
        }

        *out = bump_malloc(ally, sizeof(ast_t));
        **out = ast_create(ast->loc, T_LIST_NODE, (size_t)value, next);
        return OK;
    }
    case T_LIST: {
        ast_t *head = (ast_t *)(ast->ptr & 0xffffffffffffff);
        if (head == NULL) return OK;
        ast_t *fst = (ast_t *)head->metadata;
        ast_t *rest = (ast_t *)(head->ptr & 0xffffffffffffff);

        err_t err = cg_eval(cg, ally, &fst);
        if (err != OK) return err;

        if ((type_t)(fst->ptr >> 56) != T_FN) {
            return ERR_NOT_APPLICABLE;
        }

        uint8_t flags = (fst->metadata >> 56);
        err_t (*fn)(cg_t *cg, bump_t *ally, ast_t **out, ast_t *params)
            = (void *)(fst->ptr & 0xffffffffffffff);

        bool is_macro = flags & 0b1;
        if (!is_macro && rest != NULL) {
            err_t err = cg_eval(cg, ally, &rest);
            if (err != OK) return err;
        }

        *out = NULL;
        err = fn(cg, ally, out, rest);
        if (err != OK) return err;
        assert(*out != NULL);

        return OK;
    }
    case T_ARRAY:
        return cg_eval_seq(cg, ally, out);
    case T_COMPOUND:
        return cg_eval_seq(cg, ally, out);
    }
}

err_t cg_eval_seq(cg_t *cg, bump_t *ally, ast_t **out)
{
    ast_t *ast = *out;
    cg->loc = ast->loc;
    ast_t *head = (ast_t *)(ast->ptr & 0xffffffffffffff);
    if (head == NULL) return OK;
    err_t err = cg_eval(cg, ally, &head);
    if (err != OK) return err;
    *out = bump_malloc(ally, sizeof(ast_t));
    **out = ast_create(ast->loc, T_ARRAY, ast->metadata, head);
    return OK;
}
