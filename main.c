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

// What do I do? Write helper functions for type-checking then type-check
// parameters in cg_add and printf the result in parenthesis. *out will be
// the type of the output.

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
// Example:
// fn cg_add(a, b) {
//     typecheck::<number>(a, b);
//     // returns an rvalue, can also return a binding like `varname`
//     return f"({a}+{b})";
// }
//
// fn cg_eval(expr) {
//     let number(a, b) = expr;
//
//     if comptime {
//         printf("{cg_add(a, b)}")
//     } else {
//         printf("printf("{cg_add(a, b)}")")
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
// More notes: In the first phase (lisp->C) you DON'T need another phase for
// lisp->AST C->C. It seems like you would because type-checked AST no temporary
// strings but you have all the information you need before any extra passes.
// (Don't do any extra type-checking passes, lisp->C->C is all you need.).
// Extra type-checking passes are only neccessary for type inference which we
// don't do.
//
// More example:
// Input: (define (x i32) (+ 1 (+ 1 1)))
//
// // In reality this function will just print to stdout,
// // instead of creating intermediate strings.
// cg_define(name, params) string {
//     (name, type) = name.typecheck::<(symbol, type)>();
//     value = params.one();
//     return f"{type} {name} = {value.eval()}";
// }
//
// Output: int32_t x = 1+(1+1);

void pprint(ast_wol_t *ast);
void printerr(err_t err, loc_t loc);

err_t add(cg_t *cg, bump_t *ally, ast_wol_t *out, ast_wol_t params)
{
    ast_wl_t *head = (void *)(params.ptr & 0xffffffffffffff);
    if (head == NULL) return ERR_ARITY_MISMATCH;

    ast_wl_t *fst = (void *)head->inn->metadata;
    // type-check fst list node

    ast_wl_t *ptr = (void *)(head->inn->ptr & 0xffffffffffffff);
    for (; ptr != NULL; ptr = (void *)(ptr->inn->ptr & 0xffffffffffffff)) {
        // type-check the rest of the nodes
    }

    // then add them together, like (+ a b c) -> "a+b+c"
    // also you need to cast them and ensure no weird C implicit-ness
    // also you can coerce integers according to some rules, see numtype_t

    assert(0 && "TODO");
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
    case ERR_ARITY_MISMATCH:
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