#ifndef H_COMMON
#define H_COMMON
#include "bump.h"
#include <stddef.h>
#include <stdint.h>

typedef enum Error {
    OK,
    // input was empty, safely ignorable.
    ERR_EOF,
    // hard crash, something went wrong
    ERR_UNEXPECTED_EOF,
    ERR_INVALID_DIGIT,
    ERR_NUM_TOO_BIG,

    ERR_UNOPENED_PAREN,
    ERR_UNOPENED_BRACK,
    ERR_UNOPENED_CURLY,

    ERR_UNCLOSED_PAREN,
    ERR_UNCLOSED_BRACK,
    ERR_UNCLOSED_CURLY,

    ERR_SYMBOL_NOT_FOUND,
    ERR_NOT_APPLICABLE,
    ERR_INVALID_TYPE,
    ERR_ARITY_MISMATCH,
} err_t;

typedef struct Location {
    uint32_t line;
    uint32_t col;
} loc_t;

typedef enum AstType {
    AST_NUMBER,
    AST_SYMBOL,
    AST_STRING,
    AST_LIST_NODE,
    AST_LIST,
    AST_COMPOUND,
    AST_FN,
} ast_tag_t;

// Numbers can silently coerce to any other type that fits its value.
// Silent coercion will never be lossy, truncate, overflow, or error.
//
// unsigned number coerces to T
//   if sizeof(unsigned T) >= sizeof(unsigned number)
//   or sizeof(signed T) > sizeof(unsigned number)
// signed number coerces to T
//   if sizeof(signed T) >= sizeof(signed number)
//   signed number can never coerce to unsigned number
// float coerces to double.
//
// NT_UINT, NT_SINT, NT_REAL number types are special.
// They coerce to any number that can fit their value.
// You cannot perform any arithmetic on them until you give them a solid
// type, and they will error if you try to convert them into C.
typedef enum NumberType {
    AST_NT_UINT,
    AST_NT_SINT,
    AST_NT_REAL,
} ast_numtype_t;

typedef enum Type {
    T_STRING,
    T_UINT,
    T_SINT,
    T_REAL,
    T_I8,
    T_U8,
    T_I16,
    T_U16,
    T_I32,
    T_U32,
    T_I64,
    T_U64,
    T_FLOAT,
    T_DOUBLE,
    // traverse the list to figure out the types it contains.
    T_LIST_NODE,
    // contains a T_LIST_NODE.
    T_COMPOUND,
    // unaddressable built-in function like '+'
    T_BUILTIN_FN,
} type_t;

// An ast node is 16 bytes, it contains two fields, `ptr` and `metadata`.
// The highest byte (MSB) of the ptr field is called
// the tag. It contains a `type_t` enum which stores the type of the ast
// (e.g is it a number? is it a list?). See the `type_t` struct.
//
// If the tag is a T_STRING, or T_SYMBOL the structure is the same as a
// TK_STRING and TK_SYMBOL, except with the difference that they are
// null-terminated. The length does not include the null byte. See
// `token_type_t` in `tokenize.h` for TK_* variants.
//
// If the tag is any of the T_* number types the structure is the same as a
// TK_NUMBER except there is no lower part of ptr. See `token_type_t` in
// `tokenize.h` for TK_* variants.
//
// If the tag is a T_LIST, or T_COMPOUND,
// the lower 7 bytes of `ptr` is a pointer to a T_LIST_NODE which is the start
// of the list or NULL if the list is empty. `metadata` is the length of the
// list.
// ```
// ptr
// |- 1 -|--- 7 ---|
// | tag |   head  |
// |-----|---------|
// metadata
// |-------8-------|
// |      len      |
// |---------------|
// ```
//
// If the tag is a T_LIST_NODE,
// the lower 7 bytes of `ptr` is a pointer to the rest of the list (cdr) and
// `metadata` is a pointer to the current value (car).
// ```
// ptr
// |- 1 -|--- 7 ---|
// | tag |  *cdr   |
// |-----|---------|
// metadata
// |-------8-------|
// |     *car      |
// |---------------|
// ```
//
// If the tag is a T_FN,
// the lower 7 bytes of `ptr` is a function pointer. The top-byte of `metadata`
// contains a `flags` field. The first bit of `flags` is a function (0) or macro
// (1) flag. If ast is a macro it's parameters are not eval'ed before
// being given. The lower 7 bytes of `metadata` are unused.
// The signature of the function pointer is
// ```
// ptr
// |- 1 -|--- 7 ---|
// | tag |   fn    |
// |-----|---------|
// metadata
// |- 1 -|--- 8 ---|
// |flags|         |
// |-----|---------|
// ```
typedef struct AstWithoutLocation {
    uintptr_t ptr;
    uint64_t metadata;
} ast_wol_t;

typedef struct AstWithLocation {
    ast_wol_t *inn;
    loc_t loc;
} ast_wl_t;

typedef struct AstC {
    // The resolved type of the AST node.
    // e.g (+ (i32 1) 2) would resolve to i32
    uintptr_t type;
    uintptr_t ptr;
    uint64_t metadata;
} ast_c_t;

#endif // H_COMMON