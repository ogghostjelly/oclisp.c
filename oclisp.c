#if 0 // 2>NUL & GOTO :begin
echo "\" >$null <# " >/dev/null

set -e
cd $(dirname "$0")
mkdir -p ./build
tcc -xc -DMODE_BUILD -run "$0" "$0" $@
exit

#>
Push-Location
Set-Location -Path $PSScriptRoot
New-Item ./build -ItemType Directory -Force >$null
tcc -xc -DMODE_BUILD -run $PSCommandPath $PSCommandPath $args
Pop-Location
<#

:begin
@ECHO OFF
CD /d %~dp0
MKDIR build 2>NUL
tcc -xc -DMODE_BUILD -run %0 %0 %*
EXIT /b

#endif

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <assert.h>
#include <stdarg.h>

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
  ERR_UNIMPL_QUOTE,
} err_t;

/////////////////////////////////////////////
// Platform-Specific
// 

// Execute and run a process to completion. Output its stdout to `out`.
// Takes a NULL terminated array of strings.
int exec(char *args[], FILE *out);

// A thin wrapper around execvp.
// Replaces the process image and only returns if an error occured.
int exec2(char *command, int argc, char *argv[]);

#if defined(__unix__)

#include <unistd.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>

int exec(char *args[], FILE *out) {
  assert(args[0] != NULL);

  if (fflush(out) == -1) {
    perror("fflush");
    return -1;
  }

  pid_t child = fork();
  if (child == 0) {
    if (dup2(fileno(out), fileno(stdout)) == -1) {
      perror("dup2");
      return -1;
    }

    int ecode = execvp(args[0], args);
    perror("execv");
    return ecode;
  }

  int status;
  if (waitpid(child, &status, 0) == -1) {
    perror("waitpid");
    return -1;
  }

  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

int exec2(char *command, int argc, char *argv[]) {
  char *args[argc + 2]; size_t i = 0;
  args[i++] = command;
  for (size_t j = 0; j < argc; j++) args[i++] = argv[j];
  args[i++] = NULL;

  int err = execvp(command, args);
  perror("execvp");
  return err;  
}

#elif defined(_WIN32)

#include <windows.h>
#include <io.h>

// get the minimum length of the buffer required by _fmtargs
size_t _fmtargs_len(int argc, char *argv[]) {
  size_t len = 0;
  if (argc != -1)
    for (size_t i = 0; i < argc; i++) len += strlen(argv[i]) + 1;
  else
    for (size_t i = 0; argv[i]; i++)  len += strlen(argv[i]) + 1;
  return len;
}

// strcpy but instead of returning the beginning of dest,
// it returns the character before the null terminator.
char *_fmtargs_append(char *dst, char *src) {
  while (*dst++ = *src++) ;
  dst--; // exclude NULL
  *dst++ = ' ';
  return dst;
}

// space separated list of argv.
// if argc is -1 then argv is null terminated.
void _fmtargs(int argc, char *argv[], char *buf) {
  char *end = buf;
  if (argc != -1)
    for (size_t i = 0; i < argc; i++) end = _fmtargs_append(end, argv[i]);
  else
    for (size_t i = 0; argv[i]; i++)  end = _fmtargs_append(end, argv[i]);
  *end = '\0';
}

int exec(char *args[], FILE *out) {
  assert(args[0] != NULL);

  STARTUPINFO si = {0};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi = {0};

  si.hStdOutput = (HANDLE)_get_osfhandle(fileno(out));

  char buf[_fmtargs_len(-1, args)];
  _fmtargs(-1, args, buf);

  if (!CreateProcess(NULL,
        buf,     // Command
        NULL,    // Inherit process handle
        NULL,    // Inherit thread handle
        FALSE,   // Enable handle inheritance
        0,       // Creation flag
        NULL,    // Use parent env block
        NULL,    // Use parent start dir
        &si, &pi
  )) {
    fprintf(stderr, "CreateProcess failed (%d)\n", GetLastError());
    return -1;
  }

  WaitForSingleObject(pi.hProcess, INFINITE);

  DWORD err = 0;
  GetExitCodeProcess( pi.hProcess, &err);

  CloseHandle(pi.hProcess);
  CloseHandle(pi.hThread);

  return err;
}

int exec2(char *command, int argc, char *argv[]) {
  assert(argc != -1);
    
  STARTUPINFO si = {0};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi = {0};

  char buf[_fmtargs_len(argc, argv)];
  _fmtargs(argc, argv, buf);

  if (!CreateProcess(NULL,
        buf,     // Command
        NULL,    // Inherit process handle
        NULL,    // Inherit thread handle
        TRUE,    // Enable handle inheritance
        0,       // Creation flag
        NULL,    // Use parent env block
        NULL,    // Use parent start dir
        &si, &pi
  )) {
    fprintf(stderr, "CreateProcess failed (%d)\n", GetLastError());
    return -1;
  }

  WaitForSingleObject(pi.hProcess, INFINITE);

  DWORD err = 0;
  GetExitCodeProcess( pi.hProcess, &err);

  CloseHandle(pi.hProcess);
  CloseHandle(pi.hThread);

  if (err == 0) exit(0);

  return err;
}

#endif

/////////////////////////////////////////////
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
  TK_COMPTIME,       // $
  TK_RUNTIME,        // @
  TK_STRING,         // ""
  TK_SYMBOL,         // abc
  TK_NUMBER,         // 12.34
  TK_MACRO,          // #include <stdio.h>
} tok_type_t;

typedef struct Token {
  tok_type_t type;
  uint32_t off;
  // used by multi-character tokens, like TK_STRING
  uint32_t len;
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

// create a tokenizer
tk_t tk_create(const char *inp) {
  return (tk_t){inp, 0};
}

// skips whitespace and returns false if EOF has been reached.
// call before tk_next
bool tk_cont(tk_t *tk) {
  while (tk->inp[tk->off] == ';' || isspace(tk->inp[tk->off])) {
    if (tk->inp[tk->off] == ';') while (tk->inp[tk->off] != '\0' && tk->inp[tk->off] != '\n') tk->off++;
    while (tk->inp[tk->off] != '\0' && isspace(tk->inp[tk->off])) tk->off++;
  }
  return tk->inp[tk->off] != '\0';
}

// create a string-like token, used for TK_STRING, TK_SYMBOL, TK_NUMBER, TK_MACRO
// TK_STRING len is the length of the unescaped part of the string between the quotes
// TK_SYMBOL and TK_NUMBER len is the length of the symbol or the length of the number as a string
// TK_MACRO len is the length of the macro invocation including the '#' character
tok_t str_tok(tok_type_t type, uint32_t off, uint32_t len) {
  return (tok_t){type, off, len};
}

// Returns the next token. Call tk_cont first and do not call this if tk_cont is false.
tok_t tk_next(tk_t *tk, err_t *err) {
  assert(tk_cont(tk) && "you forgot to call tk_cont before tk_next");

  char c;
  size_t o;
  
  switch (c = tk->inp[o = tk->off++]) {
  case '\'': return (tok_t){TK_QUOTE, o};
  case '`': return (tok_t){TK_QUASIQUOTE, o};
  case ',': if (tk->inp[tk->off] == '@' && (tk->off++, 1))
      { return (tok_t){TK_SPLICE_UNQUOTE, o}; }
    else
      { return (tok_t){TK_UNQUOTE, o}; }
  case '(': return (tok_t){TK_LPAREN, o};
  case ')': return (tok_t){TK_RPAREN, o};
  case '[': return (tok_t){TK_LBRACK, o};
  case ']': return (tok_t){TK_RBRACK, o};
  case '{': return (tok_t){TK_LCURLY, o};
  case '}': return (tok_t){TK_RCURLY, o};
  case '$': return (tok_t){TK_COMPTIME, o};
  case '@': return (tok_t){TK_RUNTIME, o};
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
    return str_tok(TK_STRING, o+1, len);
  }
  case '#': {
    size_t len = 1;
    // skip until newline
    while (tk->inp[tk->off] != '\0' && tk->inp[tk->off] != '\n') (tk->off++, len++);
    // including newline
    if (tk->inp[tk->off] == '\n') (tk->off++, len++);
    return str_tok(TK_MACRO, o, len);
  }
  default: {
    size_t len = 1;
    // skip until delim
    while (tk->inp[tk->off] != '\0'
           && !isspace(tk->inp[tk->off])
           && !strchr("'`,()[]{}\"$#@;", tk->inp[tk->off]))
      (tk->off++, len++);
    return str_tok(isdigit(c) ? TK_NUMBER : TK_SYMBOL, o, len);
  }
  }
}

///////////////////////////////////////
// Array List
// 

// a reallocating contiguous array.
// the size of the array is not stored, keep it out-of-band somewhere.
typedef struct ArrayList {
  size_t elsize;
  size_t cap;
  void *ptr;
} arrlist_t;

// create a new array list.
arrlist_t arrlist_new(size_t cap, size_t elsize) {
  assert(cap && "capacity must not be zero");
  void *ptr = calloc(cap, elsize);
  return (arrlist_t){elsize, cap, ptr};
}

// insert a new element at index len.
// len should be incremented outside of this function.
void *arrlist_insert(arrlist_t *list, size_t len, void *src) {
  if (len == list->cap) {
    list->ptr = realloc(list->ptr, (list->cap *= 2) * list->elsize);
  }
  void *dest = (char *)list->ptr + len * list->elsize;
  memcpy(dest, src, list->elsize);
  return dest;
}

// free the array list.
void arrlist_free(arrlist_t *list) {
  free(list->ptr);
}

///////////////////////////////////////
// FD Pool
// 

// A little overkill since fdp_t is only ever used once
// but managing files in C genuinely sucks ass without defer.

#define FDP_SIZE 8

// A free list for file descriptors.
// Can hold up to FDP_SIZE open files.
typedef struct FdPool {
  size_t freelen;
  size_t free[FDP_SIZE];
  FILE *files[FDP_SIZE];
} fdp_t;

// Create a new file descriptor pool.
fdp_t fdp_new() {
  fdp_t fdp = (fdp_t){FDP_SIZE};
  for (size_t i = 0; i < FDP_SIZE; i++) (fdp.free[i] = i, fdp.files[i] = NULL);
  return fdp;
}

// Same as fdopen but takes a pointer to the file descriptor and modifies it with the pools own file id.
// Use the new updated fd when calling fdp_close.
FILE *fdp_fdopen(fdp_t *fdp, int *fd, const char *mode) {
  FILE *file = fdopen(*fd, mode);
  if (file == NULL) return NULL;
  assert(fdp->freelen > 0 && "fdp no more space");
  *fd = fdp->free[--fdp->freelen];
  fdp->files[*fd] = file;
  return file;
}

// Close a file inside the pool.
void fdp_close(fdp_t *fdp, int fd) {
  assert(fdp->freelen < FDP_SIZE && "fdp too much space, potential double free");
  fclose(fdp->files[fd]);
  fdp->files[fd] = NULL;
  fdp->free[fdp->freelen++] = fd;
}

// Free the pool and close all the files it holds.
void fdp_free(fdp_t *fdp) {
  for (size_t i = 0; i < FDP_SIZE; i++) if (fdp->files[i] != NULL) fclose(fdp->files[i]);
}

////////////////////////////////////////
// String Interner
// 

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

typedef struct InternEntry {
  const char *key;
  size_t len;
} intern_entry_t;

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
  INTERN_EMIT_C,         // emit-c
  INTERN_KEYWORD_COUNT,
} intern_kwd_t;

intern_t intern_new(size_t cap_p2);
void intern_free(intern_t *intern);
const char *intern_reserved(intern_kwd_t kwd);
intern_entry_t *intern_get(intern_t *intern, uint32_t id);
uint32_t intern_insert(intern_t *intern, const char *key, size_t len);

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
  uint32_t *ids = malloc((1<<cap_p2) * sizeof(uint32_t));
  memset(ids, -1, (1<<cap_p2) * sizeof(uint32_t));
  arrlist_t entries = arrlist_new(1<<cap_p2, sizeof(intern_entry_t));
  intern_t intern = (intern_t){cap_p2, ids, 0, entries};
  // hash reserved keywords
  for (int i = 0; i < INTERN_KEYWORD_COUNT; i++) {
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
  while (true) {
    uint32_t origidx = hash >> (32-intern->cap_p2);
    
    // try insert
    for (int i = 0; i < 3; i++) {
      uint32_t idx = (origidx + (i*i)) & ((1lu<<intern->cap_p2)-1);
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
    intern->ids = malloc(1lu<<intern->cap_p2++ * sizeof(uint32_t));
    memset(intern->ids, -1, (1lu<<intern->cap_p2) * sizeof(uint32_t));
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

// convert an intern_kwd_t enum into its string representation.
const char *intern_reserved(intern_kwd_t kwd) {
  switch (kwd) {
  case INTERN_ADD:            return "+";
  case INTERN_ADD_ASSIGN:     return "+=";
  case INTERN_SUB:            return "-";
  case INTERN_SUB_ASSIGN:     return "-=";
  case INTERN_DIV:            return "/";
  case INTERN_DIV_ASSIGN:     return "/=";
  case INTERN_MUL:            return "*";
  case INTERN_MUL_ASSIGN:     return "*=";
  case INTERN_MOD:            return "%";
  case INTERN_MOD_ASSIGN:     return "%=";
  case INTERN_INC:            return "++";
  case INTERN_DEC:            return "--";
  case INTERN_BITAND:         return "&";
  case INTERN_BITAND_ASSIGN:  return "&=";
  case INTERN_BITOR:          return "|";
  case INTERN_BITOR_ASSIGN:   return "|=";
  case INTERN_SHL:            return "<<";
  case INTERN_SHL_ASSIGN:     return "<<=";
  case INTERN_SHR:            return ">>";
  case INTERN_SHR_ASSIGN:     return ">>=";
  case INTERN_XOR:            return "^";
  case INTERN_XOR_ASSIGN:     return "^=";
  case INTERN_EQL:            return "=";
  case INTERN_NEQ:            return "!=";
  case INTERN_GT:             return ">";
  case INTERN_GTE:            return ">=";
  case INTERN_LT:             return "<";
  case INTERN_LTE:            return "<=";
  case INTERN_AND:            return "and";
  case INTERN_OR:             return "or";
  case INTERN_DEF:            return "define";
  case INTERN_FN:             return "fn";
  case INTERN_IF:             return "if";
  case INTERN_FOR:            return "for";
  case INTERN_WHILE:          return "while";
  case INTERN_CONTINUE:       return "continue";
  case INTERN_BREAK:          return "break";
  case INTERN_RETURN:         return "return";
  case INTERN_QUOTE:          return "quote";
  case INTERN_QUASIQUOTE:     return "quasiquote";
  case INTERN_UNQUOTE:        return "unquote";
  case INTERN_SPLICE_UNQUOTE: return "splice-unquote";
  case INTERN_RUNTIME:        return "runtime";
  case INTERN_COMPTIME:       return "comptime";
  case INTERN_UNDERSCORE:     return "_";
  case INTERN_EMIT_C:     return "emit-c";
  default: assert(0 && "invalid kwd"); return NULL;
  }
}

////////////////////////////////////////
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

// associated data of an ast node.
// data stores something different depending on the type of the ast node.
typedef union AstData {
  uint32_t extra;
  struct {
    ast_id value;
    ast_id next;
  } list;
} ast_data_t;

// an ast node
typedef struct Ast {
  ast_type_t tag;  // type of this node.
  uint32_t off;    // location, offset into file
  ast_data_t data; // data about this node.
} ast_t;

#define AST_NULL ((ast_id){-1})

ast_pool_t ast_pool_new(size_t cap);
ast_id ast_pool_add(ast_pool_t *pool, ast_t ast);
ast_t ast_pool_get(ast_pool_t *pool, ast_id id);
void ast_pool_free(ast_pool_t *pool);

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

// replace the lists next ptr with `next` then return the new end of the list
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

// iterate through a list
typedef struct ListIterator {
  ast_pool_t *pool;
  bool is_short;
  ast_id value;
  ast_id next;
} ast_lsiter_t;

// create a new list iterator
ast_lsiter_t ast_lsiter_new(ast_pool_t *pool, ast_t ast) {
  assert(ast.tag <= AST_LIST);
  bool is_short = !(ast.tag & 1);
  ast_id value = ast.data.list.value;
  ast_id next = ast.data.list.next;
  return (ast_lsiter_t){pool, is_short, value, next};
}

// does the list still have more items?
bool ast_lsiter_cont(ast_lsiter_t *iter) {
  return !(iter->value.id == AST_NULL.id);
}

// get the next item in the list.
ast_id ast_lsiter_next(ast_lsiter_t *iter) {
  assert(ast_lsiter_cont(iter));
  ast_id ret = iter->value;
  if (iter->next.id == AST_NULL.id || iter->is_short) {
    iter->value = iter->next;
    iter->next = AST_NULL;
  } else {
    ast_t ast = ast_pool_get(iter->pool, iter->next);
    assert(ast.tag <= AST_LIST);
    bool is_short = !(ast.tag & 1);
    iter->value = ast.data.list.value;
    iter->next = ast.data.list.next;
  }
  return ret;
}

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

// create a parser.
// the parser will allocate ast nodes in the pool
// while returning ast_id handles to the nodes it allocs.
prs_t prs_create(tk_t *tk, ast_pool_t *pool, intern_t *intern) {
  return (prs_t){tk, pool, intern};
}

// prs_parse but if eof has been reached throw error `eoferr`.
// if the next token is `end` throw error `EMPTY`
ast_id prs_parse_or_eof(prs_t *prs, err_t *err, err_t eoferr, tok_type_t end) {
  assert(*err == OK);
  if (!tk_cont(prs->tk)) { *err = eoferr; return AST_NULL; }
  tok_t next_tok = tk_next(prs->tk, err);
  if (next_tok.type == end) { *err = EMPTY; return AST_NULL; }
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

// parse a shorthand like 'x or ,y into (quote x) or (unquote y)
ast_id prs_parse_shorthand(prs_t *prs, err_t *err, tok_t tok, const char *name) {
  uint32_t id = intern_insert(prs->intern, name, strlen(name));
  ast_id symbol = ast_pool_add(prs->pool, (ast_t){AST_SYMBOL, tok.off, id});
  ast_id value = prs_parse_or_eof(prs, err, ERR_EXPECTED_SHORTHAND_VALUE, -1);
  if (*err != OK) return AST_NULL;
  return ast_pool_add_list(prs->pool, AST_SHORTLIST, tok.off, symbol, value);
}

// parse a comptime shorthand, e.g $"%i"(+ 1 2) or $_(define (int x) 3)
ast_id prs_parse_comptime(prs_t *prs, err_t *err, tok_t tok) {  
  ast_id symbol = ast_pool_add(prs->pool, (ast_t){AST_SYMBOL, tok.off, INTERN_COMPTIME});

  ast_id fmt = prs_parse_or_eof(prs, err, ERR_EXPECTED_SHORTHAND_VALUE, -1);
  if (*err != OK) return AST_NULL;

  ast_id value = prs_parse_or_eof(prs, err, ERR_EXPECTED_SHORTHAND_VALUE, -1);
  if (*err != OK) return AST_NULL;

  ast_id value_ls = ast_pool_add_list(prs->pool, AST_LIST, tok.off, value, AST_NULL);
  ast_id fmt_ls = ast_pool_add_list(prs->pool, AST_LIST, tok.off, fmt, value_ls);
  ast_id symbol_ls = ast_pool_add_list(prs->pool, AST_LIST, tok.off, symbol, fmt_ls);

  return symbol_ls;
}

// parse a C macro
ast_id prs_parse_macro(prs_t *prs, err_t *err, tok_t tok) {
  ast_id symbol = ast_pool_add(prs->pool, (ast_t){AST_SYMBOL, tok.off, INTERN_EMIT_C});
  ast_id string = ast_pool_add(prs->pool, (ast_t){AST_STRING, tok.off, tok.len});
  ast_id string_ls = ast_pool_add_list(prs->pool, AST_LIST, tok.off, string, AST_NULL);
  ast_id symbol_ls = ast_pool_add_list(prs->pool, AST_LIST, tok.off, symbol, string_ls);
  return symbol_ls;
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
    case TK_COMPTIME: return prs_parse_comptime(prs, err, tok);
    case TK_RUNTIME: return prs_parse_shorthand(prs, err, tok, "runtime");
    case TK_MACRO: return prs_parse_macro(prs, err, tok);
    case TK_STRING:
      return ast_pool_add(prs->pool, (ast_t){AST_STRING, tok.off, tok.len});
    case TK_SYMBOL: {
      const char *start = prs->tk->inp + tok.off;
      uint32_t id = intern_insert(prs->intern, start, tok.len);
      return ast_pool_add(prs->pool, (ast_t){AST_SYMBOL, tok.off, id});
    }
    case TK_NUMBER:
      return ast_pool_add(prs->pool, (ast_t){AST_NUMBER, tok.off, tok.len});
    default: assert(0 && "unknown token"); return AST_NULL;
  }
}

///////////////////////////////////////
// Print
// 

void ast_print(prs_t *prs, FILE *out, ast_t ast);
void ast_print_id(prs_t *prs, FILE *out, ast_id id);

// print a space separated list of ast nodes.
void ast_print_list(prs_t *prs, FILE *out, ast_t ast) {
  ast_lsiter_t iter = ast_lsiter_new(prs->pool, ast);
  if (!ast_lsiter_cont(&iter)) return;
  ast_print_id(prs, out, ast_lsiter_next(&iter));

  while (ast_lsiter_cont(&iter)) {
    ast_id ast = ast_lsiter_next(&iter);
    fprintf(out, " ");
    ast_print_id(prs, out, ast);
  }
}

// print an ast node given its id.
void ast_print_id(prs_t *prs, FILE *out, ast_id id) {
  ast_print(prs, out, ast_pool_get(prs->pool, id));
}

// print an ast node.
void ast_print(prs_t *prs, FILE *out, ast_t ast) {
  switch (ast.tag) {   
  case AST_SHORTCOMPOUND:
  case AST_COMPOUND:
    fprintf(out, "{");
    ast_print_list(prs, out, ast);
    fprintf(out, "}");
    break;
  case AST_SHORTLIST:
  case AST_LIST:
    fprintf(out, "(");
    ast_print_list(prs, out, ast);
    fprintf(out, ")");
    break;
  case AST_STRING: {
    fprintf(out, "\"");
    const char *start = prs->tk->inp + ast.off;
    size_t len = ast.data.extra;
    // string is already stored escaped
    // so we dont need to escape special character sequences
    for (int i = 0; i < len; i++) {
      fprintf(out, "%c", start[i]);
    }
    fprintf(out, "\"");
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

// generates C code from a lisp AST.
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

// create a new codegenerator
cg_t cg_create(prs_t *prs, FILE *out) {
  return (cg_t){prs, out, true, (ast_t){-1, -1, -1}};
}

void cgprint_begin(cg_t *cg) { if (cg->runtime) fprintf(cg->out, "printf(\""); }
void cgprint_end(cg_t *cg) { if (cg->runtime) fprintf(cg->out, "\");"); }
void cgprint_put(cg_t *cg, char c) {
  if (cg->runtime && (c == '"' || c == '\\')) fputc('\\', cg->out);
  if (cg->runtime && (c == '%')) fputc('%', cg->out);
  if (cg->runtime && (c == '\n')) { fputs("\\n", cg->out); return; }
  fputc(c, cg->out);
}

// prints C code to the code-generator.
void cgprint(cg_t *cg, char const *restrict format, ...) {
  va_list ap;

  va_start(ap, format);
  size_t size = vsnprintf(NULL, 0, format, ap) + 1;
  va_end(ap);

  if (size > 1) {
    va_start(ap, format);
    char buf[size];
    vsnprintf(buf, size, format, ap);
    va_end(ap);

    cgprint_begin(cg);
    char *ptr = buf;
    while (*ptr) cgprint_put(cg, *ptr++);
    cgprint_end(cg);
  }
}

// emit a list of `delim` separated values.
// `prefix` is prepended to every value. `postfix` is appended to every value.
// `begin` is prepended to the whole output. `end` is appended to the whole output.
// if the length of iter is below `minlen` and minlen != -1 ERR_ARITY_MISMATCH is thrown.
// if the length of iter is above `maxlen` and maxlen != -1 ERR_ARITY_MISMATCH is thrown.
// each value is emitted using the given `emit` function.
void cg_emit_join_adv(cg_t *cg, void (*emit)(cg_t *, ast_id, err_t *err), ast_lsiter_t iter, err_t *err,
                      int8_t minlen, int8_t maxlen, bool add_spacing,
                      const char *begin, const char *prefix, const char *postfix, const char *delim, const char *end) {
  cgprint(cg, "%s", begin);
  uint8_t len = 0;
  
  if (ast_lsiter_cont(&iter) && (len++, 1)) {
    cgprint(cg, "%s", prefix);
    emit(cg, ast_lsiter_next(&iter), err);
    if (*err != OK) return;
    cgprint(cg, "%s", postfix);
  }
  
  while (ast_lsiter_cont(&iter) && (len++, 1)) {
    if (add_spacing) cgprint(cg, " %s ", delim);
    else cgprint(cg, "%s", delim);
    cgprint(cg, "%s", prefix);
    emit(cg, ast_lsiter_next(&iter), err);
    if (*err != OK) return;
    cgprint(cg, "%s", postfix);
  }

  if (maxlen != -1 && len > maxlen) *err = ERR_ARITY_MISMATCH;
  if (minlen != -1 && len < minlen) *err = ERR_ARITY_MISMATCH;
  cgprint(cg, "%s", end);
}

// emit a list of `delim` separated values.
void cg_emit_join(cg_t *cg, ast_lsiter_t iter, err_t *err, const char *begin, const char *delim, const char *end) {
  cg_emit_join_adv(cg, cg_emit_id, iter, err, 0, -1, false, begin, "", "", delim, end);
}
// emit an operator that can take any amount of params, e.g 1+2+3+4+5
void cg_emit_anyop(cg_t *cg, ast_lsiter_t iter, err_t *err, const char *op) {
  cg_emit_join_adv(cg, cg_emit_id, iter, err, 1, -1, true, "(", "", "", op, ")");
}
// emit postfix as a C comma operator, e.g (++ x y) compiles to (x++,y++)
void cg_emit_postfix(cg_t *cg, ast_lsiter_t iter, err_t *err, const char *op) {
  cg_emit_join_adv(cg, cg_emit_id, iter, err, 1, -1, false, "(", "", op, ", ", ")");
}
// emit a binary operation that can take only two params, e.g (x >= y)
void cg_emit_binop(cg_t *cg, ast_lsiter_t iter, err_t *err, const char *op) {
  cg_emit_join_adv(cg, cg_emit_id, iter, err, 2, 2, true, "(", "", "", op, ")");
}

// emit a type+name pair. e.g `void main` or `int x`
void cg_emit_tn(cg_t *cg, ast_id id, err_t *err) {
  ast_t ast = ast_pool_get(cg->prs->pool, id);
  if (ast.tag > AST_LIST) { *err = ERR_TYPE_MISMATCH; return; }
  ast_lsiter_t iter = ast_lsiter_new(cg->prs->pool, ast);
  cg_emit_join_adv(cg, cg_emit_id, iter, err, 2, 2, false, "", "", "", " ", "");
}
// emit the params of a function signature. e.g (int argc, char** argv)
void cg_emit_params(cg_t *cg, ast_t ast, err_t *err) {
  if (ast.tag > AST_LIST) { *err = ERR_TYPE_MISMATCH; return; }
  ast_lsiter_t iter = ast_lsiter_new(cg->prs->pool, ast);
  cg_emit_join_adv(cg, cg_emit_tn, iter, err, 0, -1, false, "(", "", "", ", ", ")");
}
// emit a block
void cg_emit_block(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  cg_emit_join_adv(cg, cg_emit_id, iter, err, 0, -1, false, "{", "", ";", "", "}");
}

// emit a definiton. e.g `int x = 3`
void cg_emit_def(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  // lhs
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_tn(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // rhs
  cgprint(cg, " = ");
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // eof
  if (ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
}

// emit a function. e.g `int main() {}`
void cg_emit_fn(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  // def
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_tn(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // params
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_params(cg, ast_pool_get(cg->prs->pool, ast_lsiter_next(&iter)), err);
  if (*err != OK) return;
  // body
  cgprint(cg, " ");
  cg_emit_block(cg, iter, err);
}

// emit an if statement. e.g `if (cond) {} else {}`
void cg_emit_if(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  // cond
  cgprint(cg, "if (");
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  cgprint(cg, ") {");
  // body
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // else
  cgprint(cg, "} else {");
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  cgprint(cg, "}");
  // eof
  if (ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
}

// emit a basic control flow operator, e.g `continue` and `break`
void cg_emit_cf(cg_t *cg, ast_lsiter_t iter, err_t *err, const char *op) {
  cgprint(cg, "%s", op);
  // eof
  if (ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
}

// emit a control flow operator with one parameter, e.g `return`
void cg_emit_cf1(cg_t *cg, ast_lsiter_t iter, err_t *err, const char *op) {
  // value
  cgprint(cg, op);
  cgprint(cg, " ");
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // eof
  if (ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
}

// emit a for loop
void cg_emit_for(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  // init
  cgprint(cg, "for (");
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // cond
  cgprint(cg, "; ");
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // inc
  cgprint(cg, "; ");
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // body
  cgprint(cg, ") ");
  cg_emit_block(cg, iter, err);
}

// emit a while loop
void cg_emit_while(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  // cond
  cgprint(cg, "while (");
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  cg_emit_id(cg, ast_lsiter_next(&iter), err);
  if (*err != OK) return;
  // body
  cgprint(cg, ") ");
  cg_emit_block(cg, iter, err);
}

// emit a comptime expression, e.g (comptime "%i" (+ 1 2)) compiles to printf("%i", 1 + 2)
void cg_emit_comptime(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  ast_t fmt = ast_pool_get(cg->prs->pool, ast_lsiter_next(&iter));
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  ast_id value = ast_lsiter_next(&iter);
  
  bool prev = cg->runtime;
  cg->runtime = false;
  if (fmt.tag == AST_SYMBOL && fmt.data.extra == INTERN_UNDERSCORE) {
    cg_emit_id(cg, value, err);
  } else {
    cgprint(cg, "printf(");
    cg_emit(cg, fmt, err);
    cgprint(cg, ", ");
    cg_emit_id(cg, value, err);
    cgprint(cg, ");");
  }
  cg->runtime = prev;
  if (*err != OK) return;

  // eof
  if (ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
}

// emit a runtime statement
void cg_emit_runtime(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  ast_id value = ast_lsiter_next(&iter);

  bool prev = cg->runtime;
  cg->runtime = true;
  cg_emit_id(cg, value, err);
  if (*err != OK) return;
  cg->runtime = prev;

  // eof
  if (ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
}

// emit raw C with (emit-c "int main() {}")
void cg_emit_c(cg_t *cg, ast_lsiter_t iter, err_t *err) {
  if (!ast_lsiter_cont(&iter)) { *err = ERR_ARITY_MISMATCH; return; };
  ast_t string = ast_pool_get(cg->prs->pool, ast_lsiter_next(&iter));
  if (string.tag != AST_STRING) { *err = ERR_TYPE_MISMATCH; return; };
  const char *start = cg->prs->tk->inp + string.off;
  size_t len = string.data.extra;
  cgprint_begin(cg);
  for (size_t i = 0; i < len; i++) cgprint_put(cg, start[i]);
  cgprint_end(cg);
}

// emit the result of calling a keyword like (kwd params), e.g (+ 1 2) or (runtime x).
void cg_emit_kwd(cg_t *cg, intern_kwd_t kwd, err_t *err, ast_lsiter_t args) {
  switch  (kwd) {
  case INTERN_ADD:            return cg_emit_anyop(cg, args, err, "+");
  case INTERN_ADD_ASSIGN:     return cg_emit_anyop(cg, args, err, "+=");
  case INTERN_SUB:            return cg_emit_anyop(cg, args, err, "-");
  case INTERN_SUB_ASSIGN:     return cg_emit_anyop(cg, args, err, "-=");
  case INTERN_DIV:            return cg_emit_anyop(cg, args, err, "/");
  case INTERN_DIV_ASSIGN:     return cg_emit_anyop(cg, args, err, "/=");
  case INTERN_MUL:            return cg_emit_anyop(cg, args, err, "*");
  case INTERN_MUL_ASSIGN:     return cg_emit_anyop(cg, args, err, "*=");
  case INTERN_MOD:            return cg_emit_anyop(cg, args, err, "%");
  case INTERN_MOD_ASSIGN:     return cg_emit_anyop(cg, args, err, "%=");
  case INTERN_BITAND:         return cg_emit_anyop(cg, args, err, "&");
  case INTERN_BITAND_ASSIGN:  return cg_emit_anyop(cg, args, err, "&=");
  case INTERN_BITOR:          return cg_emit_anyop(cg, args, err, "|");
  case INTERN_BITOR_ASSIGN:   return cg_emit_anyop(cg, args, err, "|=");
  case INTERN_XOR:            return cg_emit_anyop(cg, args, err, "^");
  case INTERN_XOR_ASSIGN:     return cg_emit_anyop(cg, args, err, "^=");
  case INTERN_INC:            return cg_emit_postfix(cg, args, err, "++");
  case INTERN_DEC:            return cg_emit_postfix(cg, args, err, "--");
  case INTERN_SHL:            return cg_emit_binop(cg, args, err, "<<");
  case INTERN_SHL_ASSIGN:     return cg_emit_binop(cg, args, err, "<<=");
  case INTERN_SHR:            return cg_emit_binop(cg, args, err, ">>");
  case INTERN_SHR_ASSIGN:     return cg_emit_binop(cg, args, err, ">>=");
  case INTERN_EQL:            return cg_emit_binop(cg, args, err, "==");
  case INTERN_NEQ:            return cg_emit_binop(cg, args, err, "!=");
  case INTERN_GT:             return cg_emit_binop(cg, args, err, ">");
  case INTERN_GTE:            return cg_emit_binop(cg, args, err, ">=");
  case INTERN_LT:             return cg_emit_binop(cg, args, err, "<");
  case INTERN_LTE:            return cg_emit_binop(cg, args, err, "<=");
  case INTERN_AND:            return cg_emit_anyop(cg, args, err, "&&");
  case INTERN_OR:             return cg_emit_anyop(cg, args, err, "||");
  case INTERN_DEF:            return cg_emit_def(cg, args, err);
  case INTERN_FN:             return cg_emit_fn(cg, args, err);
  case INTERN_IF:             return cg_emit_if(cg, args, err);
  case INTERN_FOR:            return cg_emit_for(cg, args, err);
  case INTERN_WHILE:          return cg_emit_while(cg, args, err);
  case INTERN_CONTINUE:       return cg_emit_cf(cg, args, err, "continue");
  case INTERN_BREAK:          return cg_emit_cf(cg, args, err, "break");
  case INTERN_RETURN:         return cg_emit_cf1(cg, args, err, "return");
  case INTERN_QUOTE:          { *err = ERR_UNIMPL_QUOTE; return; };
  case INTERN_QUASIQUOTE:     { *err = ERR_UNIMPL_QUOTE; return; };
  case INTERN_UNQUOTE:        { *err = ERR_UNIMPL_QUOTE; return; };
  case INTERN_SPLICE_UNQUOTE: { *err = ERR_UNIMPL_QUOTE; return; };
  case INTERN_RUNTIME:        return cg_emit_runtime(cg, args, err);
  case INTERN_COMPTIME:       return cg_emit_comptime(cg, args, err);
  case INTERN_UNDERSCORE:     { *err = ERR_INVALID_RESERVED_KWD; return; };
  case INTERN_EMIT_C:         return cg_emit_c(cg, args, err);
  case INTERN_KEYWORD_COUNT: assert(0 && "invalid kwd");
  }
}

// Convert an oclisp AST into C code given its id.
void cg_emit_id(cg_t *cg, ast_id id, err_t *err) {
  cg_emit(cg, ast_pool_get(cg->prs->pool, id), err);
}

void cg_emit_inner(cg_t *cg, ast_t ast, err_t *err);
// Convert an oclisp AST into C code.
void cg_emit(cg_t *cg, ast_t ast, err_t *err) {
  cg_emit_inner(cg, ast, err);
  if (*err != OK && cg->culprit.tag == -1) {
    cg->culprit = ast;
  }
}

void cg_emit_inner(cg_t *cg, ast_t ast, err_t *err) {
  switch (ast.tag) {
  case AST_SHORTCOMPOUND:
  case AST_COMPOUND:
    cg_emit_join(cg, ast_lsiter_new(cg->prs->pool, ast), err, "{", ", ", "}");
    break;
  case AST_SHORTLIST:
  case AST_LIST: {
    ast_lsiter_t iter = ast_lsiter_new(cg->prs->pool, ast);
    // empty list emits nothing.
    // (for () (< i 10) (++ i)) will compile to for (; i < 10; i++) {}
    if (!ast_lsiter_cont(&iter)) { return; }

    // if first element in the list is a keyword.
    // then run the codegen for that keyword
    ast_t fst = ast_pool_get(cg->prs->pool, ast_lsiter_next(&iter));    
    if (fst.tag == AST_SYMBOL && fst.data.extra < INTERN_KEYWORD_COUNT) {
      return cg_emit_kwd(cg, fst.data.extra, err, iter);
    }

    // emit the list as a function call
    // (a b c) will compile to a(b, c)
    cg_emit(cg, fst, err);
    if (*err != OK) return;
    cg_emit_join(cg, iter, err, "(", ", ", ")");
    break;
  }
  case AST_SYMBOL: {
    uint32_t id = ast.data.extra;
    // disallow use of reserved keywords
    if (id < INTERN_KEYWORD_COUNT) {
      *err = ERR_INVALID_RESERVED_KWD;
      return;
    }
    intern_entry_t *entry = intern_get(cg->prs->intern, id);
    cgprint_begin(cg);
    for (int i = 0; i < entry->len; i++) { cgprint_put(cg, entry->key[i]); }
    cgprint_end(cg);
    break;
  }
  case AST_STRING: {
    const char *start = cg->prs->tk->inp + ast.off;
    size_t len = ast.data.extra;
    cgprint_begin(cg);
    cgprint_put(cg, '\"');
    for (int i = 0; i < len; i++) { cgprint_put(cg, start[i]); }
    cgprint_put(cg, '\"');
    cgprint_end(cg);
    break;
  }
  case AST_NUMBER: {
    const char *start = cg->prs->tk->inp + ast.off;
    size_t len = ast.data.extra;
    cgprint_begin(cg);
    for (int i = 0; i < len; i++) { cgprint_put(cg, start[i]); }
    cgprint_end(cg);
    break;
  }
  }
}

///////////////////////////////////////
// Utils
//

// report error
void rerror(tk_t *tk, size_t off, err_t err) {
  if (off > 0) off--;
  
  // print the error message
  switch (err) {
  case OK: fprintf(stderr, "ok"); break;
  case EMPTY: fprintf(stderr, "unexpected eof (this is a bug, please report)"); break;
  case ERR_UNCLOSED_QUOTE: fprintf(stderr, "unclosed string expected \""); break;
  case ERR_UNCLOSED_LPAREN: fprintf(stderr, "unclosed ( expected )"); break;
  case ERR_UNCLOSED_LBRACK: fprintf(stderr, "unclosed [ expected ]"); break;
  case ERR_UNCLOSED_LCURLY: fprintf(stderr, "unclosed { expected }"); break;
  case ERR_UNOPENED_RPAREN: fprintf(stderr, "unopened )"); break;
  case ERR_UNOPENED_RBRACK: fprintf(stderr, "unopened ]"); break;
  case ERR_UNOPENED_RCURLY: fprintf(stderr, "unopened }"); break;
  case ERR_EXPECTED_SHORTHAND_VALUE: fprintf(stderr, "expected value"); break;
  case ERR_INVALID_RESERVED_KWD: fprintf(stderr, "invalid use of reserved keyword"); break;
  case ERR_ARITY_MISMATCH: fprintf(stderr, "arity mismatch"); break;
  case ERR_TYPE_MISMATCH: fprintf(stderr, "type mismatch"); break;
  case ERR_UNIMPL_QUOTE: fprintf(stderr, "quotation is not implemented"); break;
  }

  // print line/col
  size_t line = 1, col = 1;
  for (size_t i = 0; i < off; i++) {
    if (tk->inp[i] == '\n') (line++, col = 0);
    else col++;
  }
  fprintf(stderr, " at %lu:%lu", line, col);
  fprintf(stderr, "\n");
  
  // print the line of the error
  size_t begin = off;
  while (begin > 0 && tk->inp[begin-1] != '\n') begin--;
  size_t end = off;
  while (tk->inp[end] != '\0' && tk->inp[end] != '\n') end++;

  for (size_t i = begin; i < end; i++) fprintf(stderr, "%c", tk->inp[i]);
  fprintf(stderr, "\n");
  for (size_t i = begin; i <= end; i++) {
    if (i == off) fprintf(stderr, "^");
    else fprintf(stderr, " ");
  }
  fprintf(stderr, "\n");
}

// execute the systems C compiler with the given input and flags and return the error code it produced.
// outputs the binary to outfp
int cc(char *infp, char *outfp, char *flags[]) {
  size_t flagslen = 0; for (; flags[flagslen] != NULL; flagslen++);

  size_t argslen = 6 + flagslen;
  char *args[argslen + 1]; size_t i = 0;
  args[argslen] = NULL;
  args[i++] = "tcc";
  args[i++] = "-b";
  args[i++] = "-xc";
  args[i++] = infp;
  args[i++] = "-o";
  args[i++] = outfp;
  for (size_t j = 0; j < flagslen; j++) args[i++] = flags[j];

  fprintf(stderr, "%s", args[0]);
  for (size_t j = 1; j < argslen; j++) fprintf(stderr, " %s", args[j]);
  fprintf(stderr, "\n");
  
  return exec(args, stdout);
}

///////////////////////////////////////
// Repl
//
#if defined MODE_REPL

void repl();
int main() { while (1) repl(); }

char *readline(const char *prompt) {
  printf("%s", prompt);
  if (fflush(stdout) != 0) {
    perror("fflush(stdout)");
    return NULL;
  }

  char *buf = malloc(1024); 
  if (fgets(buf, 1024, stdin) == NULL) {
    perror("fgets(., stdin)");
    return NULL;
  }

  return buf;
}

// read-eval-print loop
void repl() {
  char *buf = readline("> ");
  if (buf == NULL) return;

  tk_t tk = tk_create(buf);
  ast_pool_t pool = ast_pool_new(1<<12);
  intern_t intern = intern_new(9);
  prs_t prs = prs_create(&tk, &pool, &intern);
  fdp_t fdp = fdp_new();

  err_t err = OK;

  char infp[] = "/tmp/oclisp-XXXXXX";
  int infd = mkstemp(infp);
  if (infd == -1) {
    perror("mkstemp");
    goto end;
  }

  FILE *in = fdp_fdopen(&fdp, &infd, "r+");
  if (in == NULL) {
    perror("fdopen");
    goto end;
  }

  fprintf(in, "#include <stdio.h>\nint main() {");

  while (tk_cont(prs.tk)) {
    tok_t tok = tk_next(prs.tk, &err);
    if (err != OK) {
      fprintf(stderr, "parse error: ");
      rerror(&tk, tk.off, err);
      goto end;
    }

    ast_id ast = prs_parse(&prs, &err, tok);
    if (err != OK) {
      fprintf(stderr, "parse error: ");
      rerror(&tk, tk.off, err);
      goto end;
    }
    if (ast.id == AST_NULL.id) continue;

    cg_t cg = cg_create(&prs, in);
    cg_emit_id(&cg, ast, &err);
    if (err != OK) {
      fprintf(stderr, "compile error: ");
      rerror(&tk, cg.culprit.off+1, err);
      goto end;
    }

    cgprint(&cg, ";");
  }

  fprintf(in, "}");
  rewind(in);

  char outfp[] = "/tmp/oclisp-XXXXXX";
  int outfd = mkstemp(outfp);
  if (outfd == -1) {
    perror("mkstemp");
    goto end;
  }

  FILE *out = fdp_fdopen(&fdp, &outfd, "r+");
  if (out == NULL) {
    perror("fdopen");
    goto end;
  }

  fprintf(stderr, "comptime : ");
  int ccerr = cc(infp, outfp, (char*[]){NULL});
  if (ccerr != 0) {
    fprintf(stderr, "non-zero exit code\n");
    goto end;
  }

 fdp_close(&fdp, infd);
 fdp_close(&fdp, outfd);

  char infp2[] = "/tmp/oclisp-XXXXXX";
  int infd2 = mkstemp(infp2);
  if (infd2 == -1) {
    perror("mkstemp");
    goto end;
  }

  FILE *in2 = fdp_fdopen(&fdp, &infd2, "r+");
  if (in2 == NULL) {
    perror("fdopen");
    goto end;
  }

  fprintf(in2, "#include <stdio.h>\nint main() {");
  int execerr = exec((char*[]){outfp, NULL}, in2);
  if (execerr != 0) {
    fprintf(stderr, "non-zero exit code\n");
    goto end;
  }
  fprintf(in2, "}");
  rewind(in2);

  char outfp2[] = "/tmp/oclisp-XXXXXX";
  int outfd2 = mkstemp(outfp2);
  if (outfd2 == -1) {
    perror("mkstemp");
    goto end;
  }

  FILE *out2 = fdp_fdopen(&fdp, &outfd2, "r+");
  if (out2 == NULL) {
    perror("fdopen");
    goto end;
  }

  fprintf(stderr, "runtime  : ");
  int ccerr2 = cc(infp2, outfp2, (char*[]){NULL});
  if (ccerr2 != 0) {
    fprintf(stderr, "non-zero exit code\n");
    goto end;
  }

  fdp_close(&fdp, infd2);
  fdp_close(&fdp, outfd2);

  int execerr2 = exec((char*[]){outfp2, NULL}, stdout);
  if (execerr2 != 0) {
    fprintf(stderr, "non-zero exit code\n");
    goto end;
  }

end:
  ast_pool_free(&pool);
  intern_free(&intern);
  fdp_free(&fdp);
  free(buf);
}

///////////////////////////////////////
// Transpile
//
#elif defined MODE_TRAN

// transpile lisp->C
int main(int argc, char *argv[]) {
  if (argc != 2) {
    fprintf(stderr, "invalid arguments.\n");
    fprintf(stderr, "Usage: ./oclisp.c tran <input.lisp>\n");
    return -1;
  }

  char *infp = argv[1];  
  FILE *in = fopen(infp, "r");
  if (ferror(in)) {
    fprintf(stderr, "failed to fopen(%s), ferror(in) = %i\n", infp, ferror(in));
    return -1;
  }

  fseek(in, 0, SEEK_END);
  long buflen = ftell(in);
  fseek(in, 0, SEEK_SET);

  const char *buf = mmap(NULL, buflen, PROT_READ, MAP_PRIVATE, fileno(in), 0);
  fclose(in);

  tk_t tk = tk_create(buf);
  ast_pool_t pool = ast_pool_new(1<<12);
  intern_t intern = intern_new(9);
  prs_t prs = prs_create(&tk, &pool, &intern);
  int errcode = 0;

  err_t err = OK;
  while (tk_cont(prs.tk)) {
    tok_t tok = tk_next(prs.tk, &err);
    if (err != OK) {
      fprintf(stderr, "parse error: ");
      rerror(&tk, tk.off, err);
      errcode = -1;
      goto end;
    }

    ast_id ast = prs_parse(&prs, &err, tok);
    if (err != OK) {
      fprintf(stderr, "parse error: ");
      rerror(&tk, tk.off, err);
      errcode = -1;
      goto end;
    }

    if (ast.id == AST_NULL.id) continue;
    cg_t cg = cg_create(&prs, stdout);
    cg_emit_id(&cg, ast, &err);
    if (err != OK) {
      fprintf(stderr, "compile error: ");
      rerror(&tk, cg.culprit.off+1, err);
      errcode = -1;
      goto end;
    }
  }

end:
  ast_pool_free(&pool);
  intern_free(&intern);
  return errcode;
}

///////////////////////////////////////
// Test
//
#elif defined MODE_TEST

void test_arrlist();
void test_intern();
void test_ast_pool();

// run testing framework
int main() {
  printf("pid = %i\n", getpid());

  printf("test_arrlist\n");
  test_arrlist();
  printf("test_intern\n");
  test_intern();
  printf("test_ast_pool\n");
  test_ast_pool();

  printf("done\n");
  return 0;
}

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
  assert(intern.entries_len == (4 + INTERN_KEYWORD_COUNT) && "4 elements were inserted");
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

///////////////////////////////////////
// Build
//
#elif defined MODE_BUILD

void help(FILE *out) {
  fprintf(out, "Build and run oclisp.c with various flags.\n");
  fprintf(out, "Build artifacts are stored in `$PWD/build/`.\n");
  fprintf(out, "<ARGS> are forwarded to subprocesses.\n");
  fprintf(out, "\n");
  fprintf(out, "Usage: ./oclisp.c <repl|tran|test|help> <ARGS>...\n");
  fprintf(out, "    repl   run the repl\n");
  fprintf(out, "    tran   transpile a lisp file to C\n");
  fprintf(out, "    test   run tests\n");
  fprintf(out, "    help   print this text\n");
}

int main(int argc, char *argv[]) {
  if (argc < 3) {
    fprintf(stderr, "not enough arguments.\n");
    help(stderr);
    return -1;
  }

  char *name = (argc--, *argv++);
  char *in = (argc--, *argv++);
  char *command = (argc--, *argv++);

  if (!strcmp(command, "repl")) {
    int errcode = cc(in, "./build/repl", (char*[]){"-DMODE_REPL",NULL});
    if (errcode != 0) return errcode;
    return exec2("./build/repl", argc, argv);
  } else if (!strcmp(command, "tran")) {
    int errcode = cc(in, "./build/tran", (char*[]){"-DMODE_TRAN",NULL});
    if (errcode != 0) return errcode;
    return exec2("./build/tran", argc, argv);
  } else if (!strcmp(command, "test")) {
    int errcode = cc(in, "./build/test", (char*[]){"-DMODE_TEST",NULL});
    if (errcode != 0) return errcode;
    return exec2("./build/test", argc, argv);
  } else if (!strcmp(command, "help")) {
    help(stdout);
  } else {
    fprintf(stderr, "unknown command %s\n", command);
    help(stderr);
    return -1;
  }
}

///////////////////////////////////////
// Invalid Mode
//
#else
int main() {
  printf("Invalid build mode. Compile with -D<MODE>\n");
  printf("<MODE> is one of:\n");
  printf("   MODE_BUILD   Self-building helper script\n");
  printf("   MODE_REPL    Interactive REPL\n");
  printf("   MODE_TRAN    Lisp file transpiler\n");
  printf("   MODE_TEST    Testing framework\n");
  printf("Any other option for mode compiles a binary that prints this message.\n");
  return -1;
}
#endif

// #>
