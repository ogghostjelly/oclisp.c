#include "bump.h"
#include "codegen.h"
#include "common.h"
#include "parse.h"
#include "symbol_table.h"
#include "tokenize.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// TODO: implement C code-gen
// (If in comtime context, add numbers, if in a runtime context. gen C)
// values can be comptime (value known) or runtime (value unknown)

void pprint(ast_t *ast);
void printerr(err_t err, loc_t loc);

err_t add(cg_t *cg, bump_t *ally, ast_t **out, ast_t *params)
{
    *out = bump_malloc(ally, sizeof(ast_t));
    **out = ast_create(cg->loc, T_NUMBER, 0, (void *)(0b10));

    while (params != NULL) {
        cg->loc = params->loc;
        ast_t *value = (ast_t *)params->metadata;
        params = (ast_t *)(params->ptr & 0xffffffffffffff);

        if ((type_t)(value->ptr >> 56) != T_NUMBER) {
            return ERR_INVALID_TYPE;
        }

        size_t outflags = (*out)->ptr & 0xffffffffffffff;
        size_t flags = value->ptr & 0xffffffffffffff;

        // is one of them a double
        if ((flags & 0b1) || (outflags & 0b1)) {
            double a;
            if (outflags & 0b1) {
                memcpy(&a, &(*out)->metadata, sizeof(double));
            } else {
                // TODO(bug): does not consider the sign flag
                a = (double)(*out)->metadata;
            }

            double b;
            if (flags & 0b1) {
                memcpy(&b, &value->metadata, sizeof(double));
            } else {
                // TODO(bug): does not consider the sign flag
                b = (double)(value->metadata);
            }

            double result = a + b;
            memcpy(&(*out)->metadata, &result, sizeof(uint64_t));
            (*out)->ptr |= 0b1;
        } else {
            // TODO(bug): does not update the sign flag
            (*out)->metadata += value->metadata;
        }
    }

    return OK;
}

int main()
{
    char inp[128];
    char *ptr = fgets(inp, sizeof inp, stdin);
    assert(ptr != NULL && errno == 0);

    bump_t ally = bump_create();
    intern_t intern = intern_create(&ally);
    tokenizer_t tk = tk_create(inp);

    ast_t ast;
    err_t err = parse(&ally, &tk, &intern, &ast);
    if (err != OK) {
        printerr(err, tk.loc);
        goto cleanup_parse;
    }

    pprint(&ast);
    printf("\n");

    symtbl_t symtbl = symtbl_create(8, rand());
    cg_t cg = cg_create(symtbl);
    ast_t *out = &ast;

    ast_t *a = bump_malloc(&ally, sizeof(ast_t));
    *a = ast_create((loc_t){0, 0}, T_FN, 0, add);
    symtbl_insert(&symtbl, "+", 1, a);

    err = cg_eval(&cg, &ally, &out);
    if (err != OK) {
        printerr(err, cg.loc);
        goto cleanup_eval;
    }

    pprint(out);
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
        break;
    case ERR_EOF:
    case ERR_UNEXPECTED_EOF:
        printf("unexpected eof");
        break;
    case ERR_INVALID_DIGIT:
        printf("invalid digit");
        break;
    case ERR_UNOPENED_PAREN:
        printf("missing opening '('");
        break;
    case ERR_UNOPENED_BRACK:
        printf("missing opening '['");
        break;
    case ERR_UNOPENED_CURLY:
        printf("missing opening '{'");
        break;
    case ERR_UNCLOSED_PAREN:
        printf("missing closing ')'");
        break;
    case ERR_UNCLOSED_BRACK:
        printf("missing closing ']'");
        break;
    case ERR_UNCLOSED_CURLY:
        printf("missing closing '}'");
        break;
    case ERR_SYMBOL_NOT_FOUND:
        printf("symbol not found");
        break;
    case ERR_NOT_APPLICABLE:
        printf("cannot call a non-function type");
        break;
    default:
        printf("idkkkk :)");
        break;
    }
    printf(" (%i:%i)\n", loc.line, loc.col);
}

void pprint(ast_t *ast)
{
    switch ((type_t)(ast->ptr >> 56)) {
    case T_NUMBER: {
        bool is_double = ast->ptr & 0b1;
        bool is_pos = ast->ptr & 0b10;

        if (is_double) {
            double v;
            memcpy(&v, &ast->metadata, sizeof(double));
            printf("%lf", v);
        } else if (is_pos) {
            printf("%lu", ast->metadata);
        } else {
            printf("%li", ast->metadata);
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
        ast_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);

        printf("(");
        for (; ptr != NULL; ptr = (void *)(ptr->ptr & 0xffffffffffffff)) {
            ast_t *ast = (void *)ptr->metadata;
            pprint(ast);
            printf(" ");
        }
        printf(")");
        break;
    }
    case T_LIST_NODE: {
        ast_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);

        printf("|");
        for (; ptr != NULL; ptr = (void *)(ptr->ptr & 0xffffffffffffff)) {
            ast_t *ast = (void *)ptr->metadata;
            pprint(ast);
            printf(" ");
        }
        printf("|");
        break;
    }
    case T_ARRAY: {
        ast_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);

        printf("[");
        for (; ptr != NULL; ptr = (void *)(ptr->ptr & 0xffffffffffffff)) {
            ast_t *ast = (void *)ptr->metadata;
            pprint(ast);
            printf(" ");
        }
        printf("]");
        break;
    }
    case T_COMPOUND: {
        ast_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);

        printf("{");
        for (; ptr != NULL; ptr = (void *)(ptr->ptr & 0xffffffffffffff)) {
            ast_t *ast = (void *)ptr->metadata;
            pprint(ast);
            printf(" ");
        }
        printf("}");
        break;
    }
    case T_FN: {
        printf("<fn>");
        break;
    }
    }
}