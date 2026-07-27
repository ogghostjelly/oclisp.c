#include "tokenize.h"
#include "common.h"
#include <assert.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

tokenizer_t tk_create(char *inp) { return (tokenizer_t){inp, 1, 0}; }

tok_t tok_create(token_type_t tag, uint64_t md, void *ptr)
{
    return (tok_t){
        (uintptr_t)ptr & ~(0xfful << 56) | ((uintptr_t)tag << 56),
        md,
    };
}

void tk_pop(tokenizer_t *t)
{
    assert(*t->inp != '\0');

    if (*t->inp == '\n') {
        t->loc.line += 1;
        t->loc.col = 0;
    } else {
        t->loc.col += 1;
    }

    t->inp++;
};

bool tk_delim(char ch)
{
    switch (ch) {
    case '(':
    case ')':
    case '[':
    case ']':
    case '{':
    case '}':
    case '\'':
    case '`':
    case ',':
    case '#':
    case '@':
    case '"':
    case ';':
    case '\0':
        return true;
    default:
        return isspace(ch);
    }
}

bool tk_cont(tokenizer_t *t)
{
    // TODO(bug): isspace needs to be given an unsigned char,
    // but we are giving it a char.

    // skip whitespace and comments
    while (isspace(*t->inp) || *t->inp == ';') {
        if (*t->inp == ';') {
            while (*t->inp != '\n' && *t->inp != '\0') tk_pop(t);
            if (*t->inp == '\n') tk_pop(t);
        } else {
            tk_pop(t); // pop space
        }
    }

    return *t->inp != '\0';
}

err_t tk_next(tokenizer_t *t, tok_t *out)
{
    assert("call `tk_cont` before `tk_next`" && *t->inp != '\0'
           && !isspace(*t->inp));

    switch (*t->inp) {
    case '(':
        tk_pop(t);
        *out = tok_create(TK_LParen, 0, 0);
        return OK;
    case ')':
        tk_pop(t);
        *out = tok_create(TK_RParen, 0, 0);
        return OK;
    case '[':
        tk_pop(t);
        *out = tok_create(TK_LBrack, 0, 0);
        return OK;
    case ']':
        tk_pop(t);
        *out = tok_create(TK_RBrack, 0, 0);
        return OK;
    case '{':
        tk_pop(t);
        *out = tok_create(TK_LCurly, 0, 0);
        return OK;
    case '}':
        tk_pop(t);
        *out = tok_create(TK_RCurly, 0, 0);
        return OK;
    case '\'':
        tk_pop(t);
        *out = tok_create(TK_Quote, 0, 0);
        return OK;
    case '`':
        tk_pop(t);
        *out = tok_create(TK_Quasiquote, 0, 0);
        return OK;
    case ',':
        tk_pop(t);
        if (*t->inp == '@') {
            tk_pop(t);
            *out = tok_create(TK_SpliceUnquote, 0, 0);
            return OK;
        } else {
            *out = tok_create(TK_Unquote, 0, 0);
            return OK;
        }
    case '#':
        tk_pop(t);
        *out = tok_create(TK_Comptime, 0, 0);
        return OK;
    case '@':
        tk_pop(t);
        *out = tok_create(TK_Runtime, 0, 0);
        return OK;
    case '"':
        tk_pop(t);
        char *start = t->inp;
        size_t len = 0;

        while (*t->inp != '\0') {
            switch (*t->inp) {
            case '"':
                tk_pop(t);
                *out = tok_create(TK_UnescapedString, len, start);
                return OK;
            case '\\':
                tk_pop(t);
                len++;
                if (*t->inp == '\0') {
                    return ERR_UNEXPECTED_EOF;
                }
                tk_pop(t);
                len++;
                break;
            default:
                tk_pop(t);
                len++;
            }
        }

        return ERR_UNEXPECTED_EOF;
    }

    if (isdigit(*t->inp) || (t->inp[0] == '-' && isdigit(t->inp[1]))
        || (t->inp[0] == '+' && isdigit(t->inp[1]))
        || (t->inp[0] == '.' && isdigit(t->inp[1]))) {

        bool pos = true;
        bool has_sign = false;
        if (*t->inp == '+' && (tk_pop(t), 1)) {
            pos = true;
            has_sign = true;
        } else if (*t->inp == '-' && (tk_pop(t), 1)) {
            pos = false;
            has_sign = true;
        }

        uint8_t base = 10;

        if (t->inp[0] == '0' && t->inp[1] == 'x') {
            tk_pop(t);
            tk_pop(t);
            base = 16;
        } else if (t->inp[0] == '0' && t->inp[1] == 'b') {
            tk_pop(t);
            tk_pop(t);
            base = 2;
        } else if (t->inp[0] == '0' && t->inp[1] == 'o') {
            tk_pop(t);
            tk_pop(t);
            base = 8;
        }

        uint64_t whole = 0;

        while (!tk_delim(*t->inp) && !(base == 10 && *t->inp == '.')) {
            uint64_t value = *t->inp;
            if (value >= 0x30 && value <= 0x39) {
                value -= 0x30;
            } else if (value >= 0x41 && value <= 0x5a) {
                value -= 0x41 - 10;
            } else if (value >= 0x61 && value <= 0x7a) {
                value -= 0x61 - 10;
            } else {
                return ERR_INVALID_DIGIT;
            }
            if (value >= base) {
                return ERR_INVALID_DIGIT;
            }
            whole = (whole * base) + value;
            tk_pop(t);
        }

        double decimal = 0;
        bool is_double = false;

        if (base == 10 && *t->inp == '.') {
            tk_pop(t);
            is_double = true;
            size_t n = 10;

            while (!tk_delim(*t->inp)) {
                char value = *t->inp;
                if (*t->inp >= 0x30 && *t->inp <= 0x39) {
                    value -= 0x30;
                } else {
                    return ERR_INVALID_DIGIT;
                }
                if (value != 0) {
                    decimal += ((double)value / (double)n);
                }
                n *= 10;
                tk_pop(t);
            }
        }

        uint64_t numdata;
        numtype_t numtype;

        if (is_double) {
            numtype = T_UNKNOWN_REAL;
            double v = (double)whole + decimal;
            v = pos ? v : -v;
            memcpy(&numdata, &v, sizeof v);
        } else if (has_sign) {
            numtype = T_UNKNOWN_SINT;
            if (whole > INT64_MAX) return ERR_NUM_TOO_BIG;
            numdata = pos ? whole : -(int64_t)whole;
        } else {
            assert(pos);
            numtype = T_UNKNOWN_UINT;
            numdata = whole;
        }

        *out = tok_create(TK_Number, numdata, (void *)(uintptr_t)numtype);
        return OK;
    } else {
        char *start = t->inp;
        size_t len = 0;
        while (!tk_delim(*t->inp)) (tk_pop(t), len++);
        assert(len != 0);
        *out = tok_create(TK_Symbol, len, start);
        return OK;
    }
}
