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

    // ast_t *a = bump_malloc(&ally, sizeof(ast_t));
    // *a = ast_create((loc_t){0, 0}, T_FN, 0, add);
    // symtbl_insert(&symtbl, "+", 1, a);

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
    case ERR_INVALID_TYPE:
        printf("invalid type");
        break;
    case ERR_NUM_TOO_BIG:
        printf("number too big");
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