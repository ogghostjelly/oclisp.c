#include "bump.h"
#include "codegen.h"
#include "common.h"
#include "intern.h"
#include "parse.h"
#include "symbol_table.h"
#include "tokenize.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define H_HELPER_IMPL
#include "helper.h"

// TODO: implement C code-gen
// (If in comptime context, add numbers, if in a runtime context. gen C)
// values can be comptime (value known) or runtime (value unknown)
// TODO: don't round-trip from ptr->int->ptr
// TODO: better helper functions, for cons-ing lists and creating symbols

void pprint(ast_wol_t *ast);
void printerr(err_t err, loc_t loc);

err_t add(cg_t *cg, bump_t *ally, ast_wol_t *out, ast_wol_t params)
{
    if (cg->execute) {
        assert(0 && "fuck! (comptime addition not yet supported)");
    } else {
        ast_wol_t *k = intern_insert(cg->intern, ally, "+", 1);
        ast_wl_t *sym = bump_malloc(ally, sizeof(ast_wl_t));
        *sym = (ast_wl_t){k, cg->loc};

        ast_wl_t *old_head = (void *)(params.ptr & 0xffffffffffffff);
        ast_wl_t *new_head = bump_malloc(ally, sizeof(ast_wl_t));
        *new_head
            = ast_wl_create(ally, cg->loc, T_LIST_NODE, (size_t)sym, old_head);

        *out = ast_wol_create(T_LIST, params.metadata + 1, new_head);
        return OK;
    }
}

int main()
{
    char inp[128];
    char *ptr = fgets(inp, sizeof inp, stdin);
    assert(ptr != NULL && errno == 0);

    bump_t ally = bump_create();
    intern_t intern = intern_create(&ally);
    tokenizer_t tk = tk_create(inp);

    ast_wl_t ast;
    err_t err = parse(&ally, &tk, &intern, &ast);
    if (err != OK) {
        printerr(err, tk.loc);
        goto cleanup_parse;
    }

    pprint(ast.inn);
    printf("\n");

    symtbl_t symtbl = symtbl_create(8, rand());
    cg_t cg = cg_create(&symtbl, &intern);
    ast_wl_t *out = &ast;

    symtbl_insert_fn(&ally, &symtbl, "+", add);

    err = cg_eval(&cg, &ally, &out);
    if (err != OK) {
        printerr(err, cg.loc);
        goto cleanup_eval;
    }

    pprint(out->inn);
    printf("\n");

cleanup_eval:
    symtbl_free(&symtbl);
cleanup_parse:
    bump_free(&ally);
    return err;
}

void printerr(err_t err, loc_t loc)
{
    switch (err) {
    case OK:
        printf("ok");
        goto end;
    case ERR_EOF:
    case ERR_UNEXPECTED_EOF:
        printf("unexpected eof");
        goto end;
    case ERR_INVALID_DIGIT:
        printf("invalid digit");
        goto end;
    case ERR_UNOPENED_PAREN:
        printf("missing opening '('");
        goto end;
    case ERR_UNOPENED_BRACK:
        printf("missing opening '['");
        goto end;
    case ERR_UNOPENED_CURLY:
        printf("missing opening '{'");
        goto end;
    case ERR_UNCLOSED_PAREN:
        printf("missing closing ')'");
        goto end;
    case ERR_UNCLOSED_BRACK:
        printf("missing closing ']'");
        goto end;
    case ERR_UNCLOSED_CURLY:
        printf("missing closing '}'");
        goto end;
    case ERR_SYMBOL_NOT_FOUND:
        printf("symbol not found");
        goto end;
    case ERR_NOT_APPLICABLE:
        printf("cannot call a non-function type");
        goto end;
    case ERR_INVALID_TYPE:
        printf("invalid type");
        goto end;
    case ERR_NUM_TOO_BIG:
        printf("number too big");
        goto end;
    }
    assert(0 && "unknown error (ICE)");
end:
    printf(" (%i:%i)\n", loc.line, loc.col);
}

void pprint(ast_wol_t *ast)
{
    switch ((type_t)(ast->ptr >> 56)) {
    case T_NUMBER: {
        numtype_t numtype = (numtype_t)(ast->ptr & 0xffffffffffffff);
        switch (numtype) {
        case T_U8:
        case T_U16:
        case T_U32:
        case T_U64:
            printf("%lu", ast->metadata);
            break;
        case T_I8:
        case T_I16:
        case T_I32:
        case T_I64:
            printf("%li", ast->metadata);
            break;
        case T_FLOAT: {
            float v;
            memcpy(&v, &ast->metadata, sizeof(float));
            printf("%f", v);
            break;
        }
        case T_DOUBLE: {
            double v;
            memcpy(&v, &ast->metadata, sizeof(double));
            printf("%lf", v);
            break;
        }
        }
        break;
    }
    case T_SYMBOL: {
        char *str = (char *)(ast->ptr & 0xffffffffffffff);
        printf("%s", str);
        break;
    }
    case T_STRING: {
        char *str = (char *)(ast->ptr & 0xffffffffffffff);
        printf("\"%s\"", str);
        break;
    }
    case T_LIST: {
        printf("(");
        ast_wl_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);
        if (ptr != NULL) pprint(ptr->inn);
        printf(")");
        break;
    }
    case T_ARRAY: {
        printf("[");
        ast_wl_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);
        if (ptr != NULL) pprint(ptr->inn);
        printf("]");
        break;
    }
    case T_COMPOUND: {
        printf("{");
        ast_wl_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);
        if (ptr != NULL) pprint(ptr->inn);
        printf("}");
        break;
    }
    case T_LIST_NODE: {
        ast_wl_t head = (ast_wl_t){ast, {0, 0}};
        ast_wl_t *ptr = &head;
        for (; ptr != NULL; ptr = (void *)(ptr->inn->ptr & 0xffffffffffffff)) {
            ast_wl_t *ast = (void *)ptr->inn->metadata;
            pprint(ast->inn);
            printf(" ");
        }
        break;
    }
    case T_FN: {
        printf("<fn>");
        break;
    }
    }
}