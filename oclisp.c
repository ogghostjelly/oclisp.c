#if 0
set -e

RUN=":"
FLAGS=""

DEBUGFLAGS="-g -fsanitize=address -fsanitize=undefined -fsanitize=leak"
case "$1" in
    ""|run) RUN=""; FLAGS="$DEBUGFLAGS" ;;
    run-gdb) RUN="/bin/env gdb"; FLAGS="-g" ;;
    build) RUN=":"; FLAGS="" ;;
    test) RUN=""; FLAGS="$DEBUGFLAGS -Dtest" ;;
    *) echo "unknown command $1, available options: run, run-gdb, build, test";
       echo "leave empty to default to run"; exit 1 ;;
esac

mkdir -p ./build
echo "gcc $FLAGS "$0" -o ./build/oclisp"
/bin/env gcc $FLAGS "$0" -o ./build/oclisp
chmod +x ./build/oclisp
echo "$RUN ./build/oclisp"
$RUN ./build/oclisp

exit 0
#endif

#include "oclisp.h"
#include <ctype.h>
#include <string.h>
#include <assert.h>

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
  uint32_t *ids= malloc((1<<cap_p2) * sizeof(uint32_t));
  memset(ids, -1, (1<<cap_p2) * sizeof(uint32_t));
  arrlist_t entries = arrlist_new(1<<cap_p2, sizeof(intern_entry_t));
  intern_t intern = (intern_t){cap_p2, ids, 0, entries};
  // hash reserved keywords
  for (int i = 0; i < INTERN_RESERVED_COUNT; i++) {
    const char *k = intern_reserved(i);
    intern_insert(&intern, k, strlen(k));
  }
  return intern;
}

// free the string interner.
void intern_free(intern_t *intern) {
  free(intern->ids);
  arrlist_free(&intern->entries);
}

const char *intern_reserved(intern_kwd_t kwd) {
  switch (kwd) {
  case INTERN_ADD:           return "+";
  case INTERN_ADD_ASSIGN:    return "+=";
  case INTERN_SUB:           return "-";
  case INTERN_SUB_ASSIGN:    return "-=";
  case INTERN_DIV:           return "/";
  case INTERN_DIV_ASSIGN:    return "/=";
  case INTERN_MUL:           return "*";
  case INTERN_MUL_ASSIGN:    return "*=";
  case INTERN_MOD:           return "%";
  case INTERN_MOD_ASSIGN:    return "%=";
  case INTERN_INC:           return "++";
  case INTERN_DEC:           return "--";
  case INTERN_BITAND:        return "&";
  case INTERN_BITAND_ASSIGN: return "&=";
  case INTERN_BITOR:         return "|";
  case INTERN_BITOR_ASSIGN:  return "|=";
  case INTERN_SHL:           return "<<";
  case INTERN_SHL_ASSIGN:    return "<<=";
  case INTERN_SHR:           return ">>";
  case INTERN_SHR_ASSIGN:    return ">>=";
  case INTERN_XOR:           return "^";
  case INTERN_XOR_ASSIGN:    return "^=";
  case INTERN_EQL:           return "=";
  case INTERN_NEQ:           return "!=";
  case INTERN_GT:            return ">";
  case INTERN_GTE:           return ">=";
  case INTERN_LT:            return "<";
  case INTERN_LTE:           return "<=";
  case INTERN_AND:           return "and";
  case INTERN_OR:            return "or";
  case INTERN_DEF:           return "define";
  case INTERN_FN:            return "fn";
  case INTERN_RESERVED_COUNT: assert(0 && "invalid kwd");
  }
}

// get a string from its id.
intern_entry_t *intern_get(intern_t *intern, uint32_t id) {
  return &((intern_entry_t *)intern->entries.ptr)[id];
}

// does bucket key match?
bool intern_buck_cmp(intern_entry_t *entry, const char *key, size_t len) {
  assert(key && "key cannot be null");
  assert(entry->key && "entry->key cannot be null");

  if (entry->len != len) return false;
  for (int i = 0; i < len; i++) {
    if (entry->key[i] != key[i]) return false;
  }

  return true;
}

// insert a string into the set.
// if eid is not -1 the insert is for rehashing an existing entry and not inserting a new entry.
// 
// rehashing only considers a slot valid if it is empty.
// two rehash calls with the same key will put it in two different slots!
// the assumption is when you rehash, all keys being inserted are unique so duplicate keys are never checked.
uint32_t intern_insert_rehash(intern_t *intern, const char *key, size_t len, uint32_t eid) {
  // fnv1a + 32-bit fibonacci hash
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
      uint32_t *id = &intern->ids[idx];

      // if rehashing, only insert if empty
      if (eid != -1) {
        if (*id == -1) {
          return *id = eid;
        } else continue;
      }

      // if empty, insert new
      if (*id == -1) {
        *id = intern->entries_len++;
        intern_entry_t e = (intern_entry_t){key, len};
        arrlist_insert(&intern->entries, *id, &e);
        return *id;
      }

      // if present, return entry
      intern_entry_t *e = intern_get(intern, *id);
      if (intern_buck_cmp(e, key, len)) {
        return *id;
      }

      // hash collison, try again
    }

    // realloc
    free(intern->ids);
    intern->ids = malloc(1<<intern->cap_p2++ * sizeof(uint32_t));
    memset(intern->ids, -1, (1<<intern->cap_p2) * sizeof(uint32_t));
    for (size_t i = 0; i < intern->entries_len; i++) {
      intern_entry_t *e = intern_get(intern, i);
      intern_insert_rehash(intern, e->key, e->len, i);
    }
  }
}

// intern a string and return its unique id.
// key must be alive as long as the hashset.
uint32_t intern_insert(intern_t *intern, const char *key, size_t len) {
  return intern_insert_rehash(intern, key, len, -1);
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

// helper function to add a list-like ast node.
ast_id ast_pool_add_list(
  ast_pool_t *pool,
  ast_type_t tag,
  uint32_t off,
  ast_id value,
  ast_id next)
{
  ast_data_t data;
  data.list.value = value;
  data.list.next = next;
  return ast_pool_add(pool, (ast_t){tag, off, data});
}

// get an ast node from the pool.
// if the ast node is a list-like see ast_pool_get_list
ast_t ast_pool_get(ast_pool_t *pool, ast_id id) {
  assert(id.id != AST_NULL.id && "cannot ast_pool_get on AST_NULL");
  ast_type_t tag = ((ast_type_t *)pool->tag.ptr)[id.id];
  uint32_t off = ((uint32_t *)pool->off.ptr)[id.id];
  uint32_t extra = ((uint32_t *)pool->extra.ptr)[id.id];
  if (tag > AST_LIST) return (ast_t){tag, off, extra};
  ast_data_t data;
  data.list.value = ((ast_id *)pool->list_value.ptr)[extra];
  data.list.next = ((ast_id *)pool->list_next.ptr)[extra];
  return (ast_t){tag, off, data};
}

ast_id ast_pool_list_append(ast_pool_t *pool, ast_id id, ast_id next) {
  uint32_t extra = ((uint32_t *)pool->extra.ptr)[id.id];
  ((ast_id *)pool->list_next.ptr)[extra] = next;
  return next;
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

  ast_id thd_ls = ast_pool_add_list(prs->pool, type, tok.off, thd, AST_NULL);
  ast_id snd_ls = ast_pool_add_list(prs->pool, type, tok.off, snd, thd_ls);
  ast_id fst_ls = ast_pool_add_list(prs->pool, type, tok.off, fst, snd_ls);

  ast_id start = fst_ls;
  ast_id end = thd_ls;
  while (1) {
    ast_id elem = prs_parse_or_eof(prs, err, eoferr, eof);
    if (*err == EMPTY && (*err = OK, 1)) return start;
    if (*err != OK) return AST_NULL;
    ast_id new_end = ast_pool_add_list(prs->pool, type, tok.off, elem, AST_NULL);
    end = ast_pool_list_append(prs->pool, end, new_end);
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
    case TK_COMMENT: assert(0 && "TODO");
  }
}

///////////////////////////////////////
// Print
// 

void ast_print_list(FILE *out, prs_t *prs, ast_t ast) {
  bool first = true;
  while (1) {
    if (!first) printf(" ");
    if (first) first = false;

    // is empty?
    if (ast.data.list.value.id == AST_NULL.id) return;
    ast_print(out, prs, ast.data.list.value);

    // is a shortlist?
    if (!(ast.tag & 1)) {
      printf(" ");
      ast_print(out, prs, ast.data.list.next);
      return;
    } else {
      // has no next element?
      if (ast.data.list.next.id == AST_NULL.id) return;
      ast = ast_pool_get(prs->pool, ast.data.list.next);
    }
  }
}

void ast_print(FILE *out, prs_t *prs, ast_id id) {
  ast_t ast = ast_pool_get(prs->pool, id);
  switch (ast.tag) {   
  case AST_SHORTCOMPOUND:
  case AST_COMPOUND:
    printf("{");
    ast_print_list(out, prs, ast);
    printf("}");
    break;
  case AST_SHORTLIST:
  case AST_LIST:
    printf("(");
    ast_print_list(out, prs, ast);
    printf(")");
    break;
  case AST_STRING: {
    printf("\"");
    const char *start = prs->tk->inp + ast.off;
    size_t len = ast.data.extra;
    // string is already stored escaped
    // so we dont need to escape special character sequences
    for (int i = 0; i < len; i++) {
      fprintf(out, "%c", start[i]);
    }
    printf("\"");
    break;
  }
  case AST_SYMBOL: {
    uint32_t id = ast.data.extra;
    intern_entry_t *entry = intern_get(prs->intern, id);
    for (int i = 0; i < entry->len; i++) {
      fprintf(out, "%c", entry->key[i]);
    }
    break;
  }
  case AST_NUMBER: {
    const char *start = prs->tk->inp + ast.off;
    size_t len = ast.data.extra;
    // number is stored as a string
    // because its easier than parsing it
    for (int i = 0; i < len; i++) {
      fprintf(out, "%c", start[i]);
    }
    break;
  }
  }
}

///////////////////////////////////////
// Codegen
//

void cg_emit_list(FILE *out, prs_t *prs, ast_t ast, err_t *err) {
  while (1) {
    if (ast.data.list.value.id == AST_NULL.id) break;
    cg_emit(out, prs, ast.data.list.value, err);
    if (*err != OK) return;
    if (!(ast.tag & 1)) {
      fprintf(out, ",");
      cg_emit(out, prs, ast.data.list.next, err);
    if (*err != OK) return;
      break;
    } else if (ast.data.list.next.id == AST_NULL.id) {
      break;
    }
    fprintf(out, ",");
    ast = ast_pool_get(prs->pool, ast.data.list.next);
  }
}

void cg_emit_kwd(FILE *out, prs_t *prs, intern_kwd_t kwd, err_t *err, bool isshort, ast_id args) {
  assert(0 && "TODO");
}

// Convert an oclisp AST into C code.
void cg_emit(FILE *out, prs_t *prs, ast_id id, err_t *err) {
  ast_t ast = ast_pool_get(prs->pool, id);
  switch (ast.tag) {
  case AST_SHORTCOMPOUND:
  case AST_COMPOUND:
    fprintf(out, "{");
    cg_emit_list(out, prs, ast, err);
    if (*err != OK) return;
    fprintf(out, "}");
    break;
  case AST_SHORTLIST:
  case AST_LIST: {
    ast_t fst = ast_pool_get(prs->pool, ast.data.list.value);
    if (fst.tag == AST_SYMBOL && fst.data.extra < INTERN_RESERVED_COUNT) {
      cg_emit_kwd(out, prs, fst.data.extra, err, !(ast.tag & 1), ast.data.list.next);
      return;
    }
    
    cg_emit(out, prs, ast.data.list.value, err);
    if (*err != OK) return;
    if (!(ast.tag & 1)) {
      fprintf(out, "(");
      cg_emit(out, prs, ast.data.list.next, err);
      if (*err != OK) return;
      fprintf(out, ")");
    } else {
      fprintf(out, "(");
      if (ast.data.list.next.id != AST_NULL.id) {
        cg_emit_list(out, prs, ast_pool_get(prs->pool, ast.data.list.next), err);
        if (*err != OK) return;
      }
      fprintf(out, ")");
    }
    break;
  }
  case AST_SYMBOL: {
    uint32_t id = ast.data.extra;
    if (id < INTERN_RESERVED_COUNT) {
      *err = ERR_INVALID_RESERVED_KWD;
      return;
    }
    intern_entry_t *entry = intern_get(prs->intern, id);
    for (int i = 0; i < entry->len; i++) {
      if (isalnum(entry->key[i]) || entry->key[i] == '_') {
        fprintf(out, "%c", entry->key[i]);
      } else {
        fprintf(out, "$%x", entry->key[i]);
      }
    }
    break;
  }
  case AST_STRING:
  case AST_NUMBER:
    ast_print(out, prs, id);
    break;
  }
}

#ifdef test
///////////////////////////////////////
// Test
//

#include <unistd.h>

void test_arrlist() {
  size_t len = 0;
  arrlist_t list = arrlist_new(128, sizeof(uint32_t));
  for (uint32_t i = 0; i < 255; i++) {
    arrlist_insert(&list, len++, &i);
    assert(((uint32_t *)list.ptr)[i] == i);
  }
  assert(list.cap == 256);
  arrlist_free(&list);
}

void test_intern() {
  intern_t intern = intern_new(1);
  uint32_t hello = intern_insert(&intern, "Hello!", 6);
  uint32_t a = intern_insert(&intern, "A", 1);
  uint32_t b = intern_insert(&intern, "B", 1);
  uint32_t c = intern_insert(&intern, "C", 1);
  uint32_t hello2 = intern_insert(&intern, "Hello!", 6);
  uint32_t a2 = intern_insert(&intern, "A", 1);
  uint32_t b2 = intern_insert(&intern, "B", 1);
  uint32_t c2 = intern_insert(&intern, "C", 1);
  assert(hello == hello2);
  assert(a == a2);
  assert(b == b2);
  assert(c == c2);
  assert(!strcmp(intern_get(&intern, hello)->key, "Hello!"));
  assert(!strcmp(intern_get(&intern, a)->key, "A"));
  assert(!strcmp(intern_get(&intern, b)->key, "B"));
  assert(!strcmp(intern_get(&intern, c)->key, "C"));
  assert(c2 == 3); // the intern list is 4 elements long
  intern_free(&intern);
}

void test_ast_pool() {
  ast_pool_t pool = ast_pool_new(1);

  // a
  ast_t b = (ast_t){0, 3};
  b.data.list.next = (ast_id){4};
  b.data.list.value = (ast_id){5};
  // b
  ast_t d = (ast_t){1, 8};
  b.data.list.next = (ast_id){9};
  b.data.list.value = (ast_id){10};
  // c
  ast_t a = (ast_t){10, 1, 2};
  // d
  ast_t c = (ast_t){20, 6, 7};
  
  ast_id a_id = ast_pool_add(&pool, a);
  ast_id b_id = ast_pool_add(&pool, b);
  ast_id c_id = ast_pool_add(&pool, c);
  ast_id d_id = ast_pool_add(&pool, d);

  ast_t new_a = ast_pool_get(&pool, a_id);
  ast_t new_b = ast_pool_get(&pool, b_id);
  ast_t new_c = ast_pool_get(&pool, c_id);
  ast_t new_d = ast_pool_get(&pool, d_id);

  assert(!memcmp(&a, &new_a, sizeof(ast_t)));
  assert(!memcmp(&b, &new_b, sizeof(ast_t)));
  assert(!memcmp(&c, &new_c, sizeof(ast_t)));
  assert(!memcmp(&d, &new_d, sizeof(ast_t)));

  ast_pool_free(&pool);
}

int main() {
  printf("pid = %i\n", getpid());

  printf("test_arrlist\n");
  test_arrlist();
  printf("test_intern\n");
  test_intern();
  printf("test_ast_pool\n");
  test_ast_pool();

  printf("done\n");
}

#else // test
///////////////////////////////////////
// Main
//

int main() {
  printf("> ");
  if (fflush(stdin) != 0) {
    fprintf(stderr, "failed to fflush(stdin). ferror(stdin) = %i\n", ferror(stdin));
    return -1;
  }
  
  char * buf = NULL;
  size_t cap = 0;
  ssize_t buf_len = getline(&buf, &cap, stdin);
  if (buf_len < 0) {
    fprintf(stderr, "failed to getline(..., stdin). ferror(stdin) = %i\n", ferror(stdin));
    return -1;
  }

  printf("got:%s\n", buf);

  tk_t tk = tk_create(buf);
  ast_pool_t pool = ast_pool_new(1<<12);
  intern_t intern = intern_new(9);
  prs_t prs = prs_create(&tk, &pool, &intern);
  int errcode = 0;

  err_t err = OK;
  while (tk_cont(prs.tk)) {
    tok_t tok = tk_next(prs.tk, &err);
    if (err != OK) {
      fprintf(stderr, "tk error: %i\n", err);
      errcode = -1;
      goto end;
    }

    ast_id ast = prs_parse(&prs, &err, tok);
    if (err != OK) {
      fprintf(stderr, "prs error: %i\n", err);
      errcode = -1;
      goto end;
    }

    if (ast.id == AST_NULL.id) continue;
    printf(">");
    ast_print(stdout, &prs, ast);
    printf("\n");
    printf(">");
    cg_emit(stdout, &prs, ast, &err);
    if (err != OK) {
      fprintf(stderr, "cg error: %i\n", err);
      goto end;
    }
    printf("\n");
  }

end:
  ast_pool_free(&pool);
  intern_free(&intern);
  free(buf);
  return errcode;
}

#endif // test
