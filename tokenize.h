#ifndef H_TOKENIZE
#define H_TOKENIZE
#include "common.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Tokenizer {
    char *inp;
    loc_t loc;
} tokenizer_t;

// The type of a token.
typedef enum TokenType {
    TK_LParen,
    TK_RParen,
    TK_LBrack,
    TK_RBrack,
    TK_LCurly,
    TK_RCurly,
    TK_Quote,
    TK_Quasiquote,
    TK_Unquote,
    TK_SpliceUnquote,
    TK_Comptime,
    TK_Runtime,
    TK_UnescapedString,
    TK_Number,
    TK_Symbol,
} token_type_t;

// The highest byte (MSB) of the ptr field is called
// the tag. It contains a `token_type_t` enum which stores the type of the
// token. See the `token_type_t` struct.
//
// If the tag is an LParen, RParen, Quote, Quasiquote, Unquote, or
// SpliceUnquote, the lower 7 bytes of `ptr` and `metadata` are zero.
// ```
// ptr
// |- 1 -|--- 7 ---|
// | tag |         |
// |-----|---------|
// metadata
// |-------8-------|
// |               |
// |---------------|
// ```
//
// If the tag is a TK_UnescapedString, or TK_Symbol,
// the lower 7 bytes of `ptr` is a pointer to the string
// and the metadata field is the length of the string. Note that
// TK_UnescapedString is an unescaped string, that means that it includes escape
// sequences like \n in the byte sequence. Strings are NOT null-terminated.
// ```
// ptr
// |- 1 -|--- 7 ---|
// | tag |   ptr   |
// |-----|---------|
// metadata
// |-------8-------|
// |      len      |
// |---------------|
// ```
//
// Storing the pointer in just 7 bytes is possible because the upper byte of a
// pointer (on most architectures) is unused (though you will get a fault if it
// is non-zero which is why you need to mask out the upper byte before
// dereferencing). See pointer tagging and top-byte-ignore.
//
// If the tag is a TK_Number,
// the lower 7 bytes of `ptr` is a `numtype_t` enum.
// `metadata` is the data holding the number. If the size of the data type is
// smaller than the size of the `metadata` field, extraneous bits will be
// zeroed. If you're trying to get a double out of the `metadata` field, you'll
// need to "bit-cast" from a uint64_t to a double. Make sure to `memcpy` instead
// of type cast, because type casting can have surprising semantics.
// ```
// ptr
// |- 1 -|--- 7 ---|
// | tag | numtype |
// |-----|---------|
// metadata
// |-------8-------|
// |      data     |
// |---------------|
// ```
typedef struct Token {
    uintptr_t ptr;
    uint64_t metadata;
} tok_t;

tokenizer_t tk_create(char *inp);

// Check if the tokenizer has reached eof.
// This must be called before each call to `tk_next`.
bool tk_cont(tokenizer_t *t);

// Get the next token in the stream. `tk_cont` must be called first.
// Tokens use the same struct as an ast node because it's faster!
// ```
// while (tk_cont(t)) {
//     tokenizer_err_t err = OK;
//     token_t tok = tk_next(t, &err);
//     assert(err == OK);
// }
// ```
err_t tk_next(tokenizer_t *t, tok_t *out);
#endif // H_TOKENIZE