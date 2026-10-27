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
// Paged List
// 

// a list that stores its contents inside a
// giant contiguous fixed-size mmap'ed memory block.
// because most os' page on-demand we can make a block
// so big that it'll never run out (4GB), so we don't
// need to worry about running out of virt addresses.
// this still costs up to 8MB of page table mappings so use it
// scarcely and only for big program-wide lists (like large object pools).
// the benefit is no need for reallocation.
//
// how to calculate the 8MB figure.
// a 4KB page needs one 8-byte (64-bit) page mapping.
// 4GB/4KB = 1048576 of pages * 8-byte per mapping = ~8MB.
// we can madvise(MADV_HUGEPAGE)
// which asks the OS to make 2MB or 4GB pages instead of 4KB.
// but madvise isnt a smoking gun its only a suggestion to the OS.
// worst-case is still 8MB.
typedef struct PagedList {
  // the address of the block.
  void *base;
  // the next free slot.
  void *next;
  // dummy pointer, why?
  // because valgrind isn't smart enough to detect
  // memleaks on unmmap'ed pages, so we make fake allocs
  // so it errors if pgls_free is not called.
  void *dummy;
} pgls_t;

pgls_t pgls_new();
void pgls_free(pgls_t *ls);
void pgls_align(pgls_t *ls, uint32_t align);
void *pgls_alloc(pgls_t *ls, void *src, size_t len);

///////////////////////////////////////
// Paged Linked List
// 

typedef struct ListHeader {
  struct ListHeader *next;
  max_align_t data[];
} list_hdr_t;

typedef struct List {
  // size of an individual element
  size_t memb_size;
  // how many pages in this list
  uint32_t page_count;
  // the amount of elements in the current page
  uint32_t page_len;
  // a pointer to the current page
  list_hdr_t *hdr;
} list_t;

list_t prs_ls_new(size_t memb_size);
void *prs_ls_get(list_t *list, uint32_t idx);
void prs_ls_insert(list_t *list, void *src);
void prs_ls_free(list_t *list);

///////////////////////////////////////
// String Interner
//

typedef struct InternBucket {
  const char *key;
  size_t len;
} intern_bucket_t;

// a string interner using a hashset data-structure
typedef struct Intern {
  // the actual capacity is 2**cap_p2 or 1 << cap_p2
  // this is because integer modulo can be a simple n & (cap_p2-1) instead of a division.
  size_t cap_p2;
  intern_bucket_t *buckets;
} intern_t;

intern_t intern_new(size_t cap_p2);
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
