#include "parse.h"
#include "bump.h"
#include "common.h"
#include "helper.h"
#include "intern.h"
#include "tokenize.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ParseOptions {
    bump_t *ally;
    tokenizer_t *t;
    intern_t *intern;
    ast_wl_t *ret;
    loc_t loc;
} parse_opt_t;

typedef struct ParseListOptions {
    ast_type_t tag;
    token_type_t close_tok;
    err_t eof_err;
} parse_ls_opt_t;

err_t parse_ast(parse_opt_t o, tok_t tok);
err_t parse_list(parse_opt_t o, parse_ls_opt_t ls);
err_t parse_shorthand(parse_opt_t o, char const *name);

// Converts the input to an un-type-checked abstract syntax tree (AST).
err_t parse(bump_t *ally, tokenizer_t *t, intern_t *intern, ast_wl_t *ast)
{
    if (!tk_cont(t)) return ERR_EOF;
    loc_t loc = t->loc;
    tok_t tok;
    err_t err = tk_next(t, &tok);
    if (err != OK) return err;
    parse_opt_t o = (parse_opt_t){ally, t, intern, ast, loc};
    return parse_ast(o, tok);
}

// Given an allocator (ally), tokenizer (t), and a token (ret). Replace ret with
// the parsed AST and return an error.
err_t parse_ast(parse_opt_t o, tok_t tok)
{
    switch ((token_type_t)(tok.ptr >> 56)) {
    case TK_LParen: {
        parse_ls_opt_t ls = {
            AST_LIST,
            TK_RParen,
            ERR_UNCLOSED_PAREN,
        };
        return parse_list(o, ls);
    }
    case TK_LBrack: {
        parse_ls_opt_t ls = {
            AST_LIST,
            TK_RBrack,
            ERR_UNCLOSED_BRACK,
        };
        return parse_list(o, ls);
    }
    case TK_LCurly: {
        parse_ls_opt_t ls = {
            AST_COMPOUND,
            TK_RCurly,
            ERR_UNCLOSED_CURLY,
        };
        return parse_list(o, ls);
    }
    case TK_Quote:
        return parse_shorthand(o, "quote");
    case TK_Quasiquote:
        return parse_shorthand(o, "quasiquote");
    case TK_Unquote:
        return parse_shorthand(o, "unquote");
    case TK_SpliceUnquote:
        return parse_shorthand(o, "splice-unquote");
    case TK_Comptime:
        return parse_shorthand(o, "comptime");
    case TK_Runtime:
        return parse_shorthand(o, "runtime");
    case TK_UnescapedString: {
        size_t inlen = tok.metadata;
        char *in = (char *)(tok.ptr & 0xffffffffffffff);
        char *end = in + inlen;

        size_t len = 0;
        char *ptr = bump_malloc(o.ally, inlen + 1);
        char *out = ptr;

        while (in != end) {
            if (*in == '\\') in++;
            len++;
            *out++ = *in++;
        }

        *out++ = '\0';
        assert(strlen(ptr) == len);

        *o.ret = ast_wl_create(o.ally, o.loc, AST_STRING, len, ptr);
        return OK;
    }
    case TK_Symbol: {
        size_t inlen = tok.metadata;
        char *in = (char *)(tok.ptr & 0xffffffffffffff);
        ast_wol_t *v = intern_insert(o.intern, o.ally, in, inlen);
        *o.ret = (ast_wl_t){v, o.loc};
        return OK;
    }
    case TK_Number: {
        ast_numtype_t tag;
        switch ((ast_numtype_t)(tok.ptr & 0xffffffffffffff)) {
        case AST_NT_UINT:
            tag = AST_NT_UINT;
            break;
        case AST_NT_SINT:
            tag = AST_NT_SINT;
            break;
        case AST_NT_REAL:
            tag = AST_NT_REAL;
            break;
        }
        *o.ret = ast_wl_create(o.ally, o.loc, AST_NUMBER, tok.metadata,
                               (void *)tag);
        return OK;
    }
    case TK_RParen:
        return ERR_UNOPENED_PAREN;
    case TK_RBrack:
        return ERR_UNOPENED_BRACK;
    case TK_RCurly:
        return ERR_UNOPENED_CURLY;
    }
}

err_t parse_list(parse_opt_t o, parse_ls_opt_t ls)
{
    ast_wl_t *fst = NULL;
    ast_wl_t *prev = NULL;
    size_t len = 0;

    while (1) {
        if (!tk_cont(o.t)) {
            return ls.eof_err;
        }

        loc_t loc = o.t->loc;
        tok_t tok;
        err_t err = tk_next(o.t, &tok);
        if (err != OK) return err;
        if ((token_type_t)(tok.ptr >> 56) == ls.close_tok) {
            break;
        }

        ast_wl_t *ast = bump_malloc(o.ally, sizeof(ast_wl_t));
        err = parse_ast((parse_opt_t){o.ally, o.t, o.intern, ast, loc}, tok);
        if (err != OK) return err;

        ast_wl_t *this = bump_malloc(o.ally, sizeof(ast_wl_t));
        *this = ast_wl_create(o.ally, loc, AST_LIST_NODE, (uintptr_t)ast, NULL);

        // set next node of previous node to this.
        if (prev != NULL) prev->inn->ptr |= (uintptr_t)this;
        // if fst is unset, fst node is this.
        if (fst == NULL) fst = this;
        // set previous node to this.
        prev = this;
        // increment len
        len++;
    }

    *o.ret = ast_wl_create(o.ally, o.loc, ls.tag, len, fst);
    return OK;
}

err_t parse_shorthand(parse_opt_t o, char const *name)
{
    ast_wl_t *ast = bump_malloc(o.ally, sizeof(ast_wl_t));
    err_t err = parse(o.ally, o.t, o.intern, ast);
    if (err != OK) return err;

    ast_wl_t *sym = bump_malloc(o.ally, sizeof(ast_wl_t));
    *sym = ast_wl_create(o.ally, o.loc, AST_SYMBOL, strlen(name), (char *)name);

    ast_wl_t *fst = bump_malloc(o.ally, sizeof(ast_wl_t));
    ast_wl_t *snd = bump_malloc(o.ally, sizeof(ast_wl_t));
    *snd = ast_wl_create(o.ally, ast->loc, AST_LIST_NODE, (uintptr_t)ast, NULL);
    *fst = ast_wl_create(o.ally, o.loc, AST_LIST_NODE, (uintptr_t)sym, snd);
    *o.ret = ast_wl_create(o.ally, o.loc, AST_LIST, 2, fst);
    return OK;
}