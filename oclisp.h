#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>

typedef enum Error {
  OK,
  EMPTY,
  ERR_UNCLOSED_QUOTE,
  ERR_UNCLOSED_LPAREN,
  ERR_UNCLOSED_LBRACK,
  ERR_UNCLOSED_LCURLY,
  ERR_UNOPENED_RPAREN,
  ERR_UNOPENED_RBRACK,
  ERR_UNOPENED_RCURLY,
  ERR_EXPECTED_SHORTHAND_VALUE,
  ERR_INVALID_RESERVED_KWD,
  ERR_ARITY_MISMATCH,
  ERR_TYPE_MISMATCH,
} err_t;

///////////////////////////////////////////
// Tokenizer
// 

// the type of a token.
typedef enum TokenType {
  TK_LPAREN,         // (
  TK_RPAREN,         // )
  TK_LBRACK,         // [
  TK_RBRACK,         // ]
  TK_LCURLY,         // {
  TK_RCURLY,         // }
  TK_QUOTE,          // '
  TK_QUASIQUOTE,     // `
  TK_UNQUOTE,        // ,
  TK_SPLICE_UNQUOTE, // ,@
  TK_COMPTIME,       // #
  TK_RUNTIME,        // @
  TK_STRING,         // ""
  TK_SYMBOL,         // abc
  TK_NUMBER,         // 12.34
  TK_COMMENT,        // ; comment
} tok_type_t;

typedef struct Token {
  tok_type_t type;
  // used by TK_STRING, TK_SYM_OR_NUM, and TK_COMMENT
  uint32_t len;
  uint32_t off;
} tok_t;

// tokenizer
typedef struct Tokenizer {
  // input buffer
  const char *inp;
  // current offset position into input buffer
  size_t off;
} tk_t;

tk_t tk_create(const char *inp);
bool tk_cont(tk_t *tk);
tok_t tk_next(tk_t *tk, err_t *err);

///////////////////////////////////////
// Array List
// 

typedef struct ArrayList {
  size_t elsize;
  size_t cap;
  void *ptr;
} arrlist_t;


arrlist_t arrlist_new(size_t cap, size_t elsize);
void *arrlist_insert(arrlist_t *list, size_t len, void *src);
void arrlist_free(arrlist_t *list);

///////////////////////////////////////
// String Interner
//

typedef struct InternEntry {
  const char *key;
  size_t len;
} intern_entry_t;

// a string interner using a hashset data-structure.
// uses fnv1a + fibonacci hashing
typedef struct Intern {
  // actual capacity is 2**cap_p2 or 1<<cap_p2
  // modulo can now be n&(cap_p2-1) instead of a division.
  size_t cap_p2;
  uint32_t *ids;
  size_t entries_len;
  arrlist_t entries;
} intern_t;

typedef enum InternKeywords {
  INTERN_ADD,            // +
  INTERN_ADD_ASSIGN,     // +=
  INTERN_SUB,            // -
  INTERN_SUB_ASSIGN,     // -=
  INTERN_DIV,            // /
  INTERN_DIV_ASSIGN,     // /=
  INTERN_MUL,            // *
  INTERN_MUL_ASSIGN,     // *=
  INTERN_MOD,            // %
  INTERN_MOD_ASSIGN,     // %=
  INTERN_BITAND,         // &
  INTERN_BITAND_ASSIGN,  // &=
  INTERN_BITOR,          // |
  INTERN_BITOR_ASSIGN,   // |=
  INTERN_XOR,            // ^
  INTERN_XOR_ASSIGN,     // ^=
  INTERN_INC,            // ++
  INTERN_DEC,            // --
  INTERN_SHL,            // <<
  INTERN_SHL_ASSIGN,     // <<=
  INTERN_SHR,            // >>
  INTERN_SHR_ASSIGN,     // >>=
  INTERN_EQL,            // =
  INTERN_NEQ,            // !=
  INTERN_GT,             // >
  INTERN_GTE,            // >=
  INTERN_LT,             // <
  INTERN_LTE,            // <=
  INTERN_AND,            // and
  INTERN_OR,             // or
  INTERN_DEF,            // define
  INTERN_FN,             // fn
  INTERN_IF,             // if
  INTERN_FOR,            // for
  INTERN_WHILE,          // while
  INTERN_CONTINUE,       // continue
  INTERN_BREAK,          // break
  INTERN_RETURN,         // return
  INTERN_QUOTE,          // quote
  INTERN_QUASIQUOTE,     // quasiquote
  INTERN_UNQUOTE,        // unquote
  INTERN_SPLICE_UNQUOTE, // splice-unquote
  INTERN_RUNTIME,        // runtime
  INTERN_COMPTIME,       // comptime
  INTERN_UNDERSCORE,     // _
  INTERN_KEYWORD_COUNT,
} intern_kwd_t;

intern_t intern_new(size_t cap_p2);
void intern_free(intern_t *intern);
const char *intern_reserved(intern_kwd_t kwd);
intern_entry_t *intern_get(intern_t *intern, uint32_t id);
uint32_t intern_insert(intern_t *intern, const char *key, size_t len);

///////////////////////////////////////
// AST
// 

// a unique identifying index into an ast_pool_t
typedef struct AstId { uint32_t id; } ast_id;

// the type of an ast node.
typedef enum AstType {
  // note: the order of these fields matter
  // type - 1 is used to convert it into a shortlist
  // type > AST_LIST is used to check if its not a list
  // !(type & 1) is used to check if its a shortlist (is even)
  AST_SHORTCOMPOUND,
  AST_COMPOUND,
  AST_SHORTLIST,
  AST_LIST,

  AST_STRING,
  AST_SYMBOL,
  AST_NUMBER,
} ast_type_t;

// an SOA pool of ast nodes.
typedef struct AstPool {
  uint32_t asts;
  arrlist_t tag;   // list of ast_type_t
  arrlist_t off;   // list of uint32_t
  arrlist_t extra; // list of uint32_t

  uint32_t lists;
  arrlist_t list_value; // list of ast_id
  arrlist_t list_next;  // list of ast_id
} ast_pool_t;

typedef union AstData {
  uint32_t extra;
  struct {
    ast_id value;
    ast_id next;
  } list;
} ast_data_t;

// an ast node
typedef struct Ast {
  ast_type_t tag;
  uint32_t off;
  ast_data_t data;
} ast_t;

#define AST_NULL ((ast_id){-1})

ast_pool_t ast_pool_new(size_t cap);
ast_id ast_pool_add(ast_pool_t *pool, ast_t ast);
ast_t ast_pool_get(ast_pool_t *pool, ast_id id);
void ast_pool_free(ast_pool_t *pool);

///////////////////////////////////////
// Parser
//

typedef struct Parser {
  tk_t *tk;
  ast_pool_t *pool;
  intern_t *intern;
} prs_t;

prs_t prs_create(tk_t *tk, ast_pool_t *pool, intern_t *intern);
ast_id prs_parse(prs_t *prs, err_t *err, tok_t tok);

///////////////////////////////////////
// Print
//

void ast_print(prs_t *prs, FILE *out, ast_t ast);
void ast_print_id(prs_t *prs, FILE *out, ast_id id);

///////////////////////////////////////
// Codegen
//

typedef struct Codegen {
  prs_t *prs;
  FILE *out;
  bool runtime;
  // if an error occured, this ast caused it
  ast_t culprit;
} cg_t;

cg_t cg_create(prs_t *prs, FILE *out);
void cg_emit(cg_t *cg, ast_t ast, err_t *err);
void cg_emit_id(cg_t *cg, ast_id id, err_t *err);
