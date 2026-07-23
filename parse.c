#include "parse.h"
#include "bump.h"
#include "common.h"
#include "intern.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ParseOptions {
    bump_t *ally;
    tokenizer_t *t;
    intern_t *intern;
    ast_t *ret;
    loc_t loc;
} parse_opt_t;

typedef struct ParseListOptions {
    type_t tag;
    token_type_t close_tok;
    err_t eof_err;
} parse_ls_opt_t;

err_t parse_ast(parse_opt_t o, tok_t tok);
err_t parse_list(parse_opt_t o, parse_ls_opt_t ls);
err_t parse_shorthand(parse_opt_t o, char const *name);

ast_t ast_create(loc_t loc, type_t tag, uint64_t md, void *ptr)
{
    return (ast_t){
        (size_t)ptr & ~(0xfful << 56) | ((size_t)tag << 56),
        md,
        loc,
    };
}

// Converts the input to an un-type-checked abstract syntax tree (AST).
err_t parse(bump_t *ally, tokenizer_t *t, intern_t *intern, ast_t *ast)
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
            T_LIST,
            TK_RParen,
            ERR_UNCLOSED_PAREN,
        };
        return parse_list(o, ls);
    }
    case TK_LBrack: {
        parse_ls_opt_t ls = {
            T_ARRAY,
            TK_RBrack,
            ERR_UNCLOSED_BRACK,
        };
        return parse_list(o, ls);
    }
    case TK_LCurly: {
        parse_ls_opt_t ls = {
            T_COMPOUND,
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

        *o.ret = ast_create(o.loc, T_STRING, len, ptr);
        return OK;
    }
    case TK_Symbol: {
        size_t inlen = tok.metadata;
        char *in = (char *)(tok.ptr & 0xffffffffffffff);
        char *ptr = intern_insert(o.intern, o.ally, in, inlen);
        *o.ret = ast_create(o.loc, T_SYMBOL, inlen, ptr);
        return OK;
    }
    case TK_Number:
        *o.ret = ast_create(o.loc, T_NUMBER, tok.metadata,
                            (void *)(tok.ptr & 0xffffffffffffff));
        return OK;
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
    ast_t *fst = NULL;
    ast_t *prev = NULL;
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

        ast_t *ast = bump_malloc(o.ally, sizeof(ast_t));
        err = parse_ast((parse_opt_t){o.ally, o.t, o.intern, ast, loc}, tok);
        if (err != OK) return err;

        ast_t *this = bump_malloc(o.ally, sizeof(ast_t));
        *this = ast_create(loc, T_LIST_NODE, (size_t)ast, NULL);

        // set next node of previous node to this.
        if (prev != NULL) prev->ptr |= (size_t)this;
        // if fst is unset, fst node is this.
        if (fst == NULL) fst = this;
        // set previous node to this.
        prev = this;
        // increment len
        len++;
    }

    *o.ret = ast_create(o.loc, ls.tag, len, fst);
    return OK;
}

err_t parse_shorthand(parse_opt_t o, char const *name)
{
    ast_t *ast = bump_malloc(o.ally, sizeof(ast_t));
    err_t err = parse(o.ally, o.t, o.intern, ast);
    if (err != OK) return err;

    ast_t *sym = bump_malloc(o.ally, sizeof(ast_t));
    *sym = ast_create(o.loc, T_SYMBOL, strlen(name), (char *)name);

    ast_t *fst = bump_malloc(o.ally, sizeof(ast_t));
    ast_t *snd = bump_malloc(o.ally, sizeof(ast_t));
    *snd = ast_create(ast->loc, T_LIST_NODE, (size_t)ast, NULL);
    *fst = ast_create(o.loc, T_LIST_NODE, (size_t)sym, snd);
    *o.ret = ast_create(o.loc, T_LIST, 2, fst);
    return OK;
}