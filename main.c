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

// What do I do? Fix codegen or delete all of it and start from scratch. The cg
// generates the types and shit. Also params should be CAst nodes. Do not change
// the structure again for the love of god (I'm so sorry I changed it again,
// forgive me). Then write rand once it's all in place.

// TODO: implement C code-gen in cg_eval
// Here is how this is going to work.
// The transpiler gets lisp and outputs comptime C which outputs runtime C.
// So it's lisp->C->C. The middle C (named IR C) executes the comptime code and
// generates the actual output C code.
//
// * lisp phase, 1:1 lisp->C transformation.
// * IR C phase, executes the comptime code and outputs the runtime code.
// * C phase, finally runtime C code that executes on the machine.
//
// C code is first serialized into a "C AST" before being serialized into UTF-8
// encoded text. The alternative is that the generators generate the C code
// directly which would probably create a lot of syntax bugs.
//
// Example:
// fn cg_add(a, b) {
//     type = typecheck::<number>(a, b);
//     // prints an rvalue, can also print a binding like `varname`
//     return CAdd(type, a, b);
// }
//
// fn cg_eval(expr) {
//     let number(a, b) = expr;
//
//     if comptime {
//         printf("{cg_add(a, b)}")
//     } else {
//         printf("printf(\"{cg_add(a, b)}\")")
//     }
// }
//
// Some notes on decisions:
// - KISS. Use strings/print to stdout. No complexity.
// - Type-check in the generation functions, not as an external thing, because
//   type-checking code can be complicated/specific to the operation being
//   performed
// - Type-check as much as possible, DO NOT let errors crop up
//   down-stream in C. No implicit behaviour, use casting where you can.
// - Macros can be implemented later on. But for now do (comptime ...) and
//   (runtime ...) keywords. Because macros are a subset of comptime/runtime.
//
// More example:
// Input: (define (x i32) (+ 1 (+ 1 1)))
//
// cg_define(name, params) string {
//     (name, type) = name.typecheck::<(symbol, type)>();
//     value = params.one();
//     // add assignment to nearest block
//     block.add(CAssign(type, name, value))
//     // assignment does not return anything
//     return CVoid;
// }
//
// Output: int32_t x = 1+(1+1);

void pprint(ast_wol_t *ast);
void printerr(err_t err, loc_t loc);

err_t cg_rand(cg_t *cg, bump_t *ally, ast_c_t *out, ast_c_t params)
{
    void *head = (void *)(params.ptr & 0xffffffffffffff);
    if (head != NULL) return ERR_ARITY_MISMATCH;
    assert(0 && "TODO (generates a function call to rand)");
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

    symtbl_insert_fn(&ally, &symtbl, "rand", cg_rand);

    ast_c_t out;
    err = cg_eval(&cg, &ally, &out, &ast);
    if (err != OK) {
        printerr(err, cg.loc);
        goto cleanup_eval;
    }

    // pprint(out->inn);
    printf("<no printer for C AST yet>\n");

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
    case ERR_ARITY_MISMATCH:
        printf("arity mismatch");
        goto end;
    }
    assert(0 && "unknown error (ICE)");
end:
    printf(" (%i:%i)\n", loc.line, loc.col);
}

void pprint(ast_wol_t *ast)
{
    switch ((ast_tag_t)(ast->ptr >> 56)) {
    case AST_NUMBER: {
        switch ((ast_numtype_t)(ast->ptr & 0xffffffffffffff)) {
        case AST_NT_UINT:
            printf("%lu", ast->metadata);
            break;
        case AST_NT_SINT:
            printf("%li", ast->metadata);
            break;
        case AST_NT_REAL: {
            double v;
            memcpy(&v, &ast->metadata, sizeof(double));
            printf("%lf", v);
            break;
        }
        }
        break;
    }
    case AST_SYMBOL: {
        char *str = (char *)(ast->ptr & 0xffffffffffffff);
        printf("%s", str);
        break;
    }
    case AST_STRING: {
        char *str = (char *)(ast->ptr & 0xffffffffffffff);
        printf("\"%s\"", str);
        break;
    }
    case AST_LIST: {
        printf("(");
        ast_wl_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);
        if (ptr != NULL) pprint(ptr->inn);
        printf(")");
        break;
    }
    case AST_COMPOUND: {
        printf("{");
        ast_wl_t *ptr = (void *)(ast->ptr & 0xffffffffffffff);
        if (ptr != NULL) pprint(ptr->inn);
        printf("}");
        break;
    }
    case AST_LIST_NODE: {
        ast_wl_t head = (ast_wl_t){ast, {0, 0}};
        ast_wl_t *ptr = &head;
        for (; ptr != NULL; ptr = (void *)(ptr->inn->ptr & 0xffffffffffffff)) {
            ast_wl_t *ast = (void *)ptr->inn->metadata;

            pprint(ast->inn);
            printf(" ");
        }
        break;
    }
    case AST_FN: {
        printf("<fn>");
        break;
    }
    }
}