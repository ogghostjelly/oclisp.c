#include "oclisp.h"
#include <ctype.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>

/////////////////////////////////////////////
// Tokenizer
// 

// create a tokenizer
tk_t tk_create(char *inp) {
  return (tk_t){inp, 0};
}

// skips whitespace and returns if EOF has been reached.
// call before tk_next
bool tk_cont(tk_t *tk) {
  while (tk->inp[tk->off] != '\0' && isspace(tk->inp[tk->off])) tk->off++;
  return tk->inp[tk->off] != '\0';
}

// create a string-like token, used for TK_STRING, TK_SYM_OR_NUM, TK_COMMENT
// TK_STRING len is the length of the unescaped part of the string between the quotes ("length=8")
// TK_SYM_OR_NUM len is the length of the symbol or the length of the number as a string
// TK_COMMENT len is the length of the comment after the ';' character
tok_t str_tok(tok_type_t type, uint32_t len, uint32_t off) {
  return (tok_t){type, len, off};
}

// Returns the next token. Call tk_cont first and do not call this if tk_cont is false.
tok_t tk_next(tk_t *tk, err_t *err) {
  assert(tk_cont(tk) && "you forgot to call tk_cont before tk_next");

  char c;
  size_t o;
  
  switch (c = tk->inp[o = tk->off++]) {
  case '\'': return (tok_t){TK_QUOTE};
  case '`': return (tok_t){TK_QUASIQUOTE};
  case ',': if (tk->inp[tk->off] == '@' && (tk->off++, 1))
      { return (tok_t){TK_SPLICE_UNQUOTE}; }
    else
      { return (tok_t){TK_UNQUOTE}; }
  case '(': return (tok_t){TK_LPAREN};
  case ')': return (tok_t){TK_RPAREN};
  case '[': return (tok_t){TK_LBRACK};
  case ']': return (tok_t){TK_RBRACK};
  case '{': return (tok_t){TK_LCURLY};
  case '}': return (tok_t){TK_RCURLY};
  case '#': return (tok_t){TK_COMPTIME};
  case '@': return (tok_t){TK_RUNTIME};
  case '"': {
    size_t len = 0;
    // skip until end of string
    while (tk->inp[tk->off] != '\0' && tk->inp[tk->off] != '"') {
      // skip next char if escaped
      if (tk->inp[tk->off] == '\\') (tk->off++, len++);
      // the last line might land us on a \0 byte
      // only pop if its not \0
      if (tk->inp[tk->off] != '\0') (tk->off++, len++);
    }
    // hit eof? error!
    if (tk->inp[tk->off++] == '\0') *err = ERR_UNCLOSED_QUOTE;
    return str_tok(TK_STRING, len, o+1);
  }
  case ';': {
    size_t len = 0;
    // skip until newline
    while (tk->inp[tk->off] != '\0' && tk->inp[tk->off] != '\n') (tk->off++, len++);
    return str_tok(TK_COMMENT, len, o+1);
  }
  default: {
    size_t len = 1;
    // skip until delim
    while (tk->inp[tk->off] != '\0'
           && !isspace(tk->inp[tk->off])
           && !strchr("'`,()[]{}#@\"", tk->inp[tk->off]))
      (tk->off++, len++);
    return str_tok(isdigit(c) ? TK_NUMBER : TK_SYMBOL, len, o);
  }
  }
}

///////////////////////////////////////
// Array List
// 

arrlist_t arrlist_new(size_t cap, size_t elsize) {
  assert(cap && "capacity must not be zero");
  void *ptr = calloc(cap, elsize);
  return (arrlist_t){elsize, cap, ptr};
}

void *arrlist_insert(arrlist_t *list, size_t len, void *src) {
  if (len == list->cap) {
    list->ptr = realloc(list->ptr, (list->cap *= 2) * list->elsize);
  }
  void *dest = list->ptr + len * list->elsize;
  memcpy(dest, src, list->elsize);
  return dest;
}

void arrlist_free(arrlist_t *list) {
  free(list->ptr);
}

///////////////////////////////////////
// Paged List
//

// create a new paged list.
pgls_t pgls_new() {
  // give me a 4GB of virtual address space!
  unsigned char *addr = mmap(NULL, UINT32_MAX, PROT_READ | PROT_WRITE,
       MAP_PRIVATE | MAP_ANONYMOUS,
       -1, 0);
  // pretty please linux give us a huge page.
  madvise(addr, UINT32_MAX, MADV_HUGEPAGE);

  return (pgls_t){addr, addr, malloc(1)};
}

// free the paged list.
void pgls_free(pgls_t *ls) {
  munmap(ls->base, UINT32_MAX);
  free(ls->dummy);
}

// use this to align the pointer of the next allocation.
// this is not needed if previous element has the same alignment.
// alignment must be a power of two
void pgls_align(pgls_t *ls, uint32_t align) {
  uint64_t align_mask = align-1;
  assert(!(align & align_mask) && "alignment must be a power of two");
  ls->next = (void *)(((uint64_t)ls->next + align_mask) & !align_mask);
}

// alloc an element of size onto the list.
// you must ensure that the element is suitably aligned
// with pgls_align
void *pgls_alloc(pgls_t *ls, void *src, size_t len) {
  return memcpy(ls->next += len, src, len);
}

///////////////////////////////////////
// Paged Linked List
//

#define LIST_PAGE_SIZE 4096
#define LIST_CAP_BYTES (LIST_PAGE_SIZE-sizeof(list_hdr_t))

// create a linked list with elements of size memb_size in bytes.
// call prs_ls_free to free its memory.
list_t prs_ls_new(size_t memb_size) {
  assert(memb_size && "size cannot be zero");
  assert(memb_size <= LIST_CAP_BYTES && "size must be less than the max capacity");
  return (list_t){memb_size, 0, 0, NULL};
}

// get the max amount of items a page can store.
size_t prs_ls_cap(list_t *list) {
  return LIST_CAP_BYTES / list->memb_size;
}

// get an item from an index.
// OOB access is unchecked and UB
// note: the length of the list is not calculated or stored.
//       you need to store it somewhere out-of-band
void *prs_ls_get(list_t *list, uint32_t idx) {
  size_t cap = prs_ls_cap(list);
  uint32_t page_idx = idx / cap;
  uint32_t page_off = idx % cap;

  // get the page the elem is in
  size_t jumps = list->page_count - page_idx - 1;
  list_hdr_t *hdr = list->hdr;
  while (jumps-- > 0) hdr = hdr->next;

  // offset into the page
  return (void *)hdr->data + page_off * list->memb_size;
}

// insert an element into the list.
// it must be of size memb_size when you constructed the list with prs_ls_new(memb_size)
void prs_ls_insert(list_t *list, void *src) {
  // is hdr NULl or not enough space?
  if (list->hdr == NULL || list->page_len == prs_ls_cap(list)) {
    // cons a new hdr to the beginning of the list
    list_hdr_t *hdr = malloc(LIST_PAGE_SIZE);
    hdr->next = list->hdr;
    list->page_len = 0;
    list->page_count++;
    list->hdr = hdr;
  }
  // set the last elem to src
  void *data = (void *)list->hdr->data;
  void *last = data + list->page_len++ * list->memb_size;
  memcpy(last, src, list->memb_size);
}

// free the list
void prs_ls_free(list_t *list) {
  // loop through the linked list and free each page
  list_hdr_t *hdr = list->hdr;
  while (hdr != NULL) {
    list_hdr_t *prev = hdr;
    hdr = hdr->next;
    free(prev);
  }
}

////////////////////////////////////////
// String Interner
// 

// fnv1a hash function
uint32_t fnv1a(const char *data, size_t size) {
  uint32_t hash = 0x811c9dc5;
  for (size_t i = 0; i < size; i++) {
    hash ^= data[i];
    hash *= 0x01000193;
  }
  return hash;
}

// create a new string interner.
// call intern_free to free its memory.
intern_t intern_new(size_t cap_p2) {
  assert(cap_p2 && "capacity cannot be zero");
  intern_bucket_t *buckets = calloc((1<<cap_p2), sizeof(intern_bucket_t));
  return (intern_t){cap_p2, buckets};
}

// free the string interner.
void intern_free(intern_t *intern) {
  free(intern->buckets);
}

// does bucket key match?
bool intern_buck_cmp(intern_bucket_t *bucket, const char *key, size_t len) {
  assert(key && "key cannot be null");
  assert(bucket->key && "bucket->key cannot be null");

  if (bucket->len != len) return false;
  for (int i = 0; i < len; i++) {
    if (bucket->key[i] != key[i]) return false;
  }

  return true;
}

// intern a string and return its unique id.
uint32_t intern_insert(intern_t *intern, const char *key, size_t len) {
  // fibonacci hash with 32-bit constant,
  // a more spread-out alternative to integer modulo.
  // 2654435769 = (2**32)/ϕ
  uint32_t hash = fnv1a(key, len) * 2654435769U;

  // try insert, if hash collision, try again at different spot (quadratic probing).
  // if exceed 3 tries, then resize the map, and try again
  // see intern_buck_try_probe
  while (true) {
    uint32_t origidx = hash >> (32-intern->cap_p2);
    
    // try insert
    for (int i = 0; i < 3; i++) {
      uint32_t idx = (origidx + (i*i)) & ((1<<intern->cap_p2)-1);
      intern_bucket_t *bucket = &intern->buckets[idx];
      // empty or matches?
      if (bucket->key != NULL && !intern_buck_cmp(bucket, key, len)) continue;
      bucket->key = key;
      bucket->len = len;
      return hash;
    }

    // realloc
    intern_t new_intern = intern_new(intern->cap_p2+1);
    for (int i = 0; i < (1<<intern->cap_p2); i++) {
      intern_bucket_t *bucket = &intern->buckets[i];
      if (bucket->key != NULL) {
        intern_insert(&new_intern, bucket->key, bucket->len);
      }
    }
    intern_free(intern);
    *intern = new_intern;
  }
}

////////////////////////////////////////
// AST
// 

// create a pool of ast objects.
// call ast_pool_free to free its memory.
ast_pool_t ast_pool_new(size_t cap) {
  return (ast_pool_t) {
    0,
    arrlist_new(cap, sizeof(ast_type_t)),
    arrlist_new(cap, sizeof(uint32_t)),
    arrlist_new(cap, sizeof(uint32_t)),
    0,
    arrlist_new(cap, sizeof(ast_id)),
    arrlist_new(cap, sizeof(ast_id)),
  };
}

// add an ast node into the pool.
ast_id ast_pool_add(ast_pool_t *pool, ast_t ast)
{
  arrlist_insert(&pool->tag, pool->asts, &ast.tag);
  arrlist_insert(&pool->off, pool->asts, &ast.off);

  if (ast.tag > AST_LIST) {
    arrlist_insert(&pool->extra, pool->asts, &ast.data.extra);
  } else {
    arrlist_insert(&pool->list_value, pool->lists, &ast.data.list.value);
    arrlist_insert(&pool->list_next, pool->lists, &ast.data.list.next);
    uint32_t id = pool->lists++;
    arrlist_insert(&pool->extra, pool->asts, &id);
  }

  return (ast_id){pool->asts++};
}

ast_id ast_pool_add_list(
  ast_pool_t *pool,
  ast_type_t tag,
  uint32_t off,
  ast_id next,
  ast_id value)
{
  ast_data_t data;
  data.list.next = next;
  data.list.value = value;
  return ast_pool_add(pool, (ast_t){tag, off, data});
}

// get an ast node from the pool.
// if the ast node is a list-like see ast_pool_get_list
ast_t ast_pool_get(ast_pool_t *pool, ast_id id) {
  ast_type_t tag = ((ast_type_t *)pool->tag.ptr)[id.id];
  uint32_t off = ((uint32_t *)pool->off.ptr)[id.id];
  uint32_t extra = ((uint32_t *)pool->extra.ptr)[id.id];
  if (tag > AST_LIST) return (ast_t){tag, off, extra};
  ast_data_t data;
  data.list.value = ((ast_id *)pool->list_value.ptr)[extra];
  data.list.next = ((ast_id *)pool->list_next.ptr)[extra];
  return (ast_t){tag, off, data};
}

// free the ast pool
void ast_pool_free(ast_pool_t *pool) {
  arrlist_free(&pool->tag);
  arrlist_free(&pool->off);
  arrlist_free(&pool->extra);
  arrlist_free(&pool->list_value);
  arrlist_free(&pool->list_next);
}

///////////////////////////////////////
// Parser
// 

// create a parser from a tokenizer and ast pool.
// the parser will allocate ast nodes in the pool
// while returning ast_id handles to the nodes it allocs.
prs_t prs_create(tk_t *tk, ast_pool_t *asts, intern_t *intern) {
  return (prs_t){tk, asts, intern};
}

// prs_parse but if eof has been reached throw error `eoferr`.
// if the next token is `end` throw error `EMPTY`
ast_id prs_parse_or_eof(prs_t *prs, err_t *err, err_t eoferr, tok_type_t end) {
  assert(*err == OK);
  if (!tk_cont(prs->tk)) {
    *err = eoferr;
    return AST_NULL;
  }
  tok_t next_tok = tk_next(prs->tk, err);
  if (next_tok.type == end) {
    *err = EMPTY;
    return AST_NULL;
  }
  if (*err != OK) return AST_NULL;
  ast_id value = prs_parse(prs, err, next_tok);
  if (*err != OK) return AST_NULL;
  return value;
}

// parse a list-like ast node
ast_id prs_parse_list(prs_t *prs, err_t *err, tok_t tok, ast_type_t type, err_t eoferr, tok_type_t eof) {
  ast_id fst = prs_parse_or_eof(prs, err, eoferr, eof);
  // list is empty
  if (*err == EMPTY && (*err = OK, 1)) return ast_pool_add_list(prs->pool, type, tok.off, AST_NULL, AST_NULL);
  if (*err != OK) return AST_NULL;
  ast_id snd = prs_parse_or_eof(prs, err, eoferr, eof);
  // list has only one elem
  if (*err == EMPTY && (*err = OK, 1)) return ast_pool_add_list(prs->pool, type, tok.off, fst, AST_NULL);
  if (*err != OK) return AST_NULL;
  ast_id thd = prs_parse_or_eof(prs, err, eoferr, eof);
  // list has two elems, use compact shortlist (type-1)
  // shortlist stores second elem in `next` instead of the next list node.
  if (*err == EMPTY && (*err = OK, 1)) return ast_pool_add_list(prs->pool, type-1, tok.off, fst, snd);
  if (*err != OK) return AST_NULL;

  // list has >2 items, construct normally

  ast_id fst_ls = ast_pool_add_list(prs->pool, type, tok.off, fst, AST_NULL);
  ast_id snd_ls = ast_pool_add_list(prs->pool, type, tok.off, snd, fst_ls);
  ast_id thd_ls = ast_pool_add_list(prs->pool, type, tok.off, thd, snd_ls);

  ast_id list = thd_ls;
  while (1) {
    ast_id elem = prs_parse_or_eof(prs, err, eoferr, eof);
    if (*err == EMPTY) return list;
    if (*err != OK) return AST_NULL;
    list = ast_pool_add_list(prs->pool, type, tok.off, elem, list);
  }
}

// parse a shorthand like 'x or #y into (quote x) or (comptime y)
ast_id prs_parse_shorthand(prs_t *prs, err_t *err, tok_t tok, const char *name) {
  uint32_t id = intern_insert(prs->intern, name, strlen(name));
  ast_id symbol = ast_pool_add(prs->pool, (ast_t){AST_SYMBOL, tok.off, id});
  ast_id value = prs_parse_or_eof(prs, err, ERR_EXPECTED_SHORTHAND_VALUE, -1);
  if (*err != OK) return AST_NULL;
  return ast_pool_add_list(prs->pool, AST_SHORTLIST, tok.off, symbol, value);
}

// parse an ast node given its first token
// the parser will pull more tokens from the token stream if it needs to.
ast_id prs_parse(prs_t *prs, err_t *err, tok_t tok) {
  switch (tok.type) {
    case TK_LPAREN: return prs_parse_list(prs, err, tok, AST_LIST, ERR_UNCLOSED_LPAREN, TK_RPAREN);
    case TK_LBRACK: return prs_parse_list(prs, err, tok, AST_LIST, ERR_UNCLOSED_LBRACK, TK_RBRACK);
    case TK_LCURLY: return prs_parse_list(prs, err, tok, AST_COMPOUND, ERR_UNCLOSED_LCURLY, TK_RCURLY);
    case TK_RPAREN: { *err = ERR_UNOPENED_RPAREN; return AST_NULL; }
    case TK_RBRACK: { *err = ERR_UNOPENED_RBRACK; return AST_NULL; }
    case TK_RCURLY: { *err = ERR_UNOPENED_RCURLY; return AST_NULL; }
    case TK_QUOTE: return prs_parse_shorthand(prs, err, tok, "quote");
    case TK_QUASIQUOTE: return prs_parse_shorthand(prs, err, tok, "quasiquote");
    case TK_UNQUOTE: return prs_parse_shorthand(prs, err, tok, "unquote");
    case TK_SPLICE_UNQUOTE: return prs_parse_shorthand(prs, err, tok, "splice-unquote");
    case TK_COMPTIME: return prs_parse_shorthand(prs, err, tok, "comptime");
    case TK_RUNTIME: return prs_parse_shorthand(prs, err, tok, "runtime");
    case TK_STRING:
      return ast_pool_add(prs->pool, (ast_t){AST_STRING, tok.off, tok.len});
    case TK_SYMBOL: {
      const char *start = prs->tk->inp + tok.off;
      uint32_t id = intern_insert(prs->intern, start, tok.len);
      return ast_pool_add(prs->pool, (ast_t){AST_SYMBOL, tok.off, id});
    }
    case TK_NUMBER:
      return ast_pool_add(prs->pool, (ast_t){AST_NUMBER, tok.off, tok.len});
    case TK_COMMENT: return AST_NULL;
  }
}

///////////////////////////////////////
// Print
// 

void ast_print(FILE *out, prs_t *prs, ast_id id) {
  ast_t ast = ast_pool_get(prs->pool, id);
  switch (ast.tag) {   
  case AST_SHORTCOMPOUND:
    assert(0 && "TODO");
    break;
  case AST_COMPOUND:
    assert(0 && "TODO");
    break;
  case AST_SHORTLIST:
    assert(0 && "TODO");
    break;
  case AST_LIST:
    assert(0 && "TODO");
    break;
  case AST_STRING: {
    printf("\"");
    const char *start = prs->tk->inp + ast.off;
    size_t len = ast.data.extra;
    for (int i = 0; i < len; i++) {
      fprintf(out, "%c", start[i]);
    }
    printf("\"");
    break;
  }
  case AST_SYMBOL: {
    assert(0 && "TODO");
    break;
  }
  case AST_NUMBER: {
    const char *start = prs->tk->inp + ast.off;
    size_t len = ast.data.extra;
    for (int i = 0; i < len; i++) {
      fprintf(out, "%c", start[i]);
    }
    break;
  }
  }
}

