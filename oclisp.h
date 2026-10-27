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
  char *inp;
  // current offset position into input buffer
  size_t off;
} tk_t;

tk_t tk_create(char *inp);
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

intern_t intern_new(size_t cap_p2);
intern_entry_t *intern_get(intern_t *intern, uint32_t id);
uint32_t intern_insert(intern_t *intern, const char *key, size_t len);
void intern_free(intern_t *intern);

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
  // type & 1 is used to check if its a shortlist (is even)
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

#define AST_NULL ((ast_id){UINT32_MAX})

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

void ast_print(FILE *out, prs_t *prs, ast_id id);
