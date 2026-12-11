#if 0
tcc "$0" -run
exit
#endif
#include <stdio.h>
#include <stdint.h>
#include <ctype.h>
#include <stdbool.h>
#include <assert.h>

typedef enum OCCTok {
  OCC_TOK_EMPTY, // no token found

  OCC_TOK_INT,      // int
  OCC_TOK_CHAR,     // char
  OCC_TOK_FLOAT,    // float
  OCC_TOK_DOUBLE,   // double
  OCC_TOK_VOID,     // void
  OCC_TOK_SHORT,    // short
  OCC_TOK_LONG,     // long
  OCC_TOK_SIGNED,   // signed
  OCC_TOK_UNSIGNED, // unsigned
  OCC_TOK_IF,       // if
  OCC_TOK_ELSE,     // else
  OCC_TOK_SWITCH,   // switch
  OCC_TOK_CASE,     // case
  OCC_TOK_DEFAULT,  // default
  OCC_TOK_FOR,      // for
  OCC_TOK_WHILE,    // while
  OCC_TOK_DO,       // do
  OCC_TOK_BREAK,    // break
  OCC_TOK_CONTINUE, // continue
  OCC_TOK_RETURN,   // return
  OCC_TOK_AUTO,     // auto
  OCC_TOK_REGISTER, // register
  OCC_TOK_STATIC,   // static
  OCC_TOK_EXTERN,   // extern
  OCC_TOK_STRUCT,   // struct
  OCC_TOK_UNION,    // union
  OCC_TOK_ENUM,     // enum
  OCC_TOK_TYPEDEF,  // typedef
  OCC_TOK_CONST,    // const
  OCC_TOK_VOLATILE, // volatile
  OCC_TOK_RESTRICT, // restrict
  OCC_TOK_SIZEOF,   // sizeof
  OCC_TOK_TYPEOF,   // typeof

  OCC_TOK_STR,    // "abc"
  OCC_TOK_LSTR,   // L"abc"
  OCC_TOK_CHSTR,  // 'a'
  OCC_TOK_LCHSTR, // L'a'

  OCC_TOK_IDENT,  // abc
  OCC_TOK_NUM,    // 12.3

  OCC_TOK_DOTS,   // ...
  OCC_TOK_LT,     // <
  OCC_TOK_LTE,    // <=
  OCC_TOK_SHL,    // <<
  OCC_TOK_SHL_A,  // <<=
  OCC_TOK_GT,     // >
  OCC_TOK_GTE,    // >=
  OCC_TOK_SHR,    // >>
  OCC_TOK_SHR_A,  // >>=
  OCC_TOK_BAND,   // &
  OCC_TOK_AND,    // &&
  OCC_TOK_BAND_A, // &=
  OCC_TOK_BOR,    // |
  OCC_TOK_OR,     // ||
  OCC_TOK_BOR_A,  // |=
  OCC_TOK_ADD,    // +
  OCC_TOK_INC,    // ++
  OCC_TOK_ADD_A,  // +=
  OCC_TOK_SUB,    // -
  OCC_TOK_DEC,    // --
  OCC_TOK_SUB_A,  // -=
  OCC_TOK_ARROW,  // ->
  OCC_TOK_NOT,    // !
  OCC_TOK_NEQ,    // !=
  OCC_TOK_A,      // =
  OCC_TOK_EQ,     // ==
  OCC_TOK_MUL,    // *
  OCC_TOK_MUL_A,  // *=
  OCC_TOK_MOD,    // %
  OCC_TOK_MOD_A,  // %=
  OCC_TOK_XOR,    // ^
  OCC_TOK_XOR_A,  // ^=
  OCC_TOK_DIV,    // /
  OCC_TOK_DIV_A,  // /=
  OCC_TOK_LPAREN, // (
  OCC_TOK_RPAREN, // )
  OCC_TOK_LBRACK, // [
  OCC_TOK_RBRACK, // ]
  OCC_TOK_LCURLY, // {
  OCC_TOK_RCURLY, // }
  OCC_TOK_COMMA,  // ,
  OCC_TOK_SEMICOLON, // ;
  OCC_TOK_COLON,  // :
  OCC_TOK_QUESTION,  // ?
  OCC_TOK_TILDE,  // ~
  OCC_TOK_TWOHASH,   // ##
  OCC_TOK_HASH,   // #
} OCCTok;

static const char *OCC_KWDS[] = {
  [OCC_TOK_INT]      = "int",
  [OCC_TOK_CHAR]     = "char",
  [OCC_TOK_FLOAT]    = "float",
  [OCC_TOK_DOUBLE]   = "double",
  [OCC_TOK_VOID]     = "void",
  [OCC_TOK_SHORT]    = "short",
  [OCC_TOK_LONG]     = "long",
  [OCC_TOK_SIGNED]   = "signed",
  [OCC_TOK_UNSIGNED] = "unsigned",
  [OCC_TOK_IF]       = "if",
  [OCC_TOK_ELSE]     = "else",
  [OCC_TOK_SWITCH]   = "switch",
  [OCC_TOK_CASE]     = "case",
  [OCC_TOK_DEFAULT]  = "default",
  [OCC_TOK_FOR]      = "for",
  [OCC_TOK_WHILE]    = "while",
  [OCC_TOK_DO]       = "do",
  [OCC_TOK_BREAK]    = "break",
  [OCC_TOK_CONTINUE] = "continue",
  [OCC_TOK_RETURN]   = "return",
  [OCC_TOK_AUTO]     = "auto",
  [OCC_TOK_REGISTER] = "register",
  [OCC_TOK_STATIC]   = "static",
  [OCC_TOK_EXTERN]   = "extern",
  [OCC_TOK_STRUCT]   = "struct",
  [OCC_TOK_UNION]    = "union",
  [OCC_TOK_ENUM]     = "enum",
  [OCC_TOK_TYPEDEF]  = "typedef",
  [OCC_TOK_CONST]    = "const",
  [OCC_TOK_VOLATILE] = "volatile",
  [OCC_TOK_RESTRICT] = "restrict",
  [OCC_TOK_SIZEOF]   = "sizeof",
  [OCC_TOK_TYPEOF]   = "typeof",
  NULL,
};

typedef enum OCCError {
  OK,
  OCC_ERR_EMPTY, // no token found
  OCC_ERR_UNCLOSED_COMMENT,
  OCC_ERR_EXPECTED_DOUBLEQUOTE,
  OCC_ERR_EXPECTED_SINGLEQUOTE,
  OCC_ERR_EXPECTED_MACRONAME,
  OCC_ERR_EXPECTED_RPAREN,
  OCC_ERR_INVALID_PP,
  OCC_ERR_INVALID_CHSTR,
  OCC_ERR_INVALID_TOKEN_IN_MACRO_PARAM
} OCCError;

typedef struct OCCState {
  OCCTok tok;      // token type
  char *tok_start; // token start pos
  char *tok_end;   // token end pos
  OCCError err;    // error indicator
  char *inp;       // input buffer
  bool bof;        // beginning of file?
  bool bol;        // beginning of line?
} OCCState;

bool issym(signed char c) { return isalnum(c) || c == '_' || c == '$' || c < 0; }

bool skips(OCCState *s, char *pat) {  
  char *ptr = s->inp;
  while (*pat && *ptr++ == *pat++)
    ;
  return *pat ? (s->inp = ptr, 1) : 0;
}

bool occ_tokeq(OCCState *s, const char *cstr) {
  if (s->tok != OCC_TOK_IDENT) return false;
  char *from = s->tok_start;
  char *to = s->tok_end;
  while (from != to && *from++ == *cstr++)
    ;
  return from == to;
}

#define OCC_NOSP -1 // dont skip spaces or linefeeds
#define OCC_NOLF 0  // dont skip line feeds
#define OCC_ALL  1  // skip both

bool occ_cont(OCCState *s, int cfg) {
  while (1) {
    char *before = s->inp;
    // skip space
    if (cfg != OCC_NOSP)
      while (isspace(*s->inp) && (cfg || *s->inp != '\n'))
        (s->bol |= *s->inp == '\n', s->inp++);
    // skip single line comment
    if (skips(s, "//"))
      while (*s->inp != '\0' && *s->inp != '\n')
        s->inp++;
    // skip multi-line comment
    if (skips(s, "/*"))
      while (!skips(s, "*/")) {
        if (*s->inp == '\0') return OCC_ERR_UNCLOSED_COMMENT;
        s->inp++;
      }
    char *after = s->inp;
    // nothing to skip, break
    if (before == after) break;
  }
  
  return *s->inp != '\0';
}

int occ_next1(OCCState *s);

int occ_next(OCCState *s) {
  int ret = occ_next1(s);
  s->bof = false;
  s->bol = false;
  return ret;
}

int occ_next1(OCCState *s) {
  assert(!s->err && "unhandled errors");

  // parse str
  if ((skips(s, "\"") && (s->tok = OCC_TOK_STR))
   || (skips(s, "L\"") && (s->tok = OCC_TOK_LSTR))
   || (skips(s, "'") && (s->tok = OCC_TOK_CHSTR))
   || (skips(s, "L'") && (s->tok = OCC_TOK_LCHSTR)))
  {
    bool singlechr = s->tok == OCC_TOK_CHSTR || s->tok == OCC_TOK_LCHSTR;
    OCCError expected_quote_err = singlechr ? OCC_ERR_EXPECTED_SINGLEQUOTE : OCC_ERR_EXPECTED_DOUBLEQUOTE;

    s->tok_start = s->inp;
    while (1) {
      switch (*s->inp) {
      case '\0':
      case '\n':
        s->err = expected_quote_err;
        return -1;
      case '\\':
        s->inp++;
        if (*s->inp != '\0') s->inp++;
        else { s->err = expected_quote_err; return -1; }
      case '"':
        s->inp++;
        break;
      default:
        s->inp++;
      }
    }
    s->tok_end = s->inp;

    // char const must be len of 1
    if (singlechr && s->tok_end - s->tok_start != 1)
      { s->err = OCC_ERR_INVALID_CHSTR; return -1; }

    return OK;
  }

  // parse sym
  if (issym(*s->inp)
   // number starts with dot
   || (*s->inp == '.' && isdigit(*(s->inp+1))))
  {
    s->tok = -1;
    s->tok_start = s->inp;
    s->inp++; // skip first char
    while (issym(*s->inp)) s->inp++;
    s->tok_end = s->inp;

    // is kwd
    for (size_t id = 0; OCC_KWDS[id]; id++) {
      if (occ_tokeq(s, OCC_KWDS[id]))
        { s->tok = id; break; }
    }

    // is num/ident
    if (s->tok == -1)
      s->tok = isdigit(*s->inp) ? OCC_TOK_NUM : OCC_TOK_IDENT;

    return OK;
  }

  // parse op
  s->tok_start = s->tok_end = s->inp;
  if (skips(s, "...")) { s->tok = OCC_TOK_DOTS; return OK; }
  if (skips(s, "<<=")) { s->tok = OCC_TOK_SHL_A; return OK; }
  if (skips(s, "<<")) { s->tok = OCC_TOK_SHL; return OK; }
  if (skips(s, "<=")) { s->tok = OCC_TOK_LTE; return OK; }
  if (skips(s, "<")) { s->tok = OCC_TOK_LT; return OK; }
  if (skips(s, ">>=")) { s->tok = OCC_TOK_SHR_A; return OK; }
  if (skips(s, ">>")) { s->tok = OCC_TOK_SHR; return OK; }
  if (skips(s, ">=")) { s->tok = OCC_TOK_GTE; return OK; }
  if (skips(s, ">")) { s->tok = OCC_TOK_GT; return OK; }
  if (skips(s, "&=")) { s->tok = OCC_TOK_BAND_A; return OK; }
  if (skips(s, "&&")) { s->tok = OCC_TOK_AND; return OK; }
  if (skips(s, "&")) { s->tok = OCC_TOK_BAND; return OK; }
  if (skips(s, "|=")) { s->tok = OCC_TOK_BOR_A; return OK; }
  if (skips(s, "||")) { s->tok = OCC_TOK_OR; return OK; }
  if (skips(s, "|")) { s->tok = OCC_TOK_BOR; return OK; }
  if (skips(s, "+=")) { s->tok = OCC_TOK_ADD_A; return OK; }
  if (skips(s, "++")) { s->tok = OCC_TOK_INC; return OK; }
  if (skips(s, "+")) { s->tok = OCC_TOK_ADD; return OK; }
  if (skips(s, "->")) { s->tok = OCC_TOK_ARROW; return OK; }
  if (skips(s, "-=")) { s->tok = OCC_TOK_SUB_A; return OK; }
  if (skips(s, "--")) { s->tok = OCC_TOK_SUB; return OK; }
  if (skips(s, "-")) { s->tok = OCC_TOK_SUB; return OK; }
  if (skips(s, "!=")) { s->tok = OCC_TOK_NEQ; return OK; }
  if (skips(s, "!")) { s->tok = OCC_TOK_NOT; return OK; }
  if (skips(s, "==")) { s->tok = OCC_TOK_EQ; return OK; }
  if (skips(s, "=")) { s->tok = OCC_TOK_A; return OK; }
  if (skips(s, "*=")) { s->tok = OCC_TOK_MUL_A; return OK; }
  if (skips(s, "*")) { s->tok = OCC_TOK_MUL; return OK; }
  if (skips(s, "%=")) { s->tok = OCC_TOK_MOD_A; return OK; }
  if (skips(s, "%")) { s->tok = OCC_TOK_MOD; return OK; }
  if (skips(s, "^=")) { s->tok = OCC_TOK_XOR_A; return OK; }
  if (skips(s, "^")) { s->tok = OCC_TOK_XOR; return OK; }
  if (skips(s, "/=")) { s->tok = OCC_TOK_DIV_A; return OK; }
  if (skips(s, "/")) { s->tok = OCC_TOK_DIV; return OK; }
  if (skips(s, "(")) { s->tok = OCC_TOK_LPAREN; return OK; }
  if (skips(s, ")")) { s->tok = OCC_TOK_RPAREN; return OK; }
  if (skips(s, "[")) { s->tok = OCC_TOK_LBRACK; return OK; }
  if (skips(s, "]")) { s->tok = OCC_TOK_RBRACK; return OK; }
  if (skips(s, "{")) { s->tok = OCC_TOK_LCURLY; return OK; }
  if (skips(s, "}")) { s->tok = OCC_TOK_RCURLY; return OK; }
  if (skips(s, ",")) { s->tok = OCC_TOK_COMMA; return OK; }
  if (skips(s, ";")) { s->tok = OCC_TOK_SEMICOLON; return OK; }
  if (skips(s, ":")) { s->tok = OCC_TOK_COLON; return OK; }
  if (skips(s, "?")) { s->tok = OCC_TOK_QUESTION; return OK; }
  if (skips(s, "~")) { s->tok = OCC_TOK_TILDE; return OK; }
  if (skips(s, "##")) { s->tok = OCC_TOK_TWOHASH; return OK; }

  // shebang
  if (skips(s, "#!") && s->bof) { while (*s->inp && *s->inp != '\n') s->inp++; return OK; }

  // macro
  if (skips(s, "#")) {
    assert(0 && "macros are unimplemented");

    if (!s->bol) { s->tok = OCC_TOK_HASH; return OK; }
    if (!occ_cont(s, OCC_NOLF)) { s->err = OCC_ERR_INVALID_PP; return -1; };
    if (occ_next(s) == -1) return -1;

    if (occ_tokeq(s, "define")) {
      if (!occ_cont(s, OCC_NOLF)) { s->err = OCC_ERR_EXPECTED_MACRONAME; return -1; }
      if (occ_next(s) == -1) return -1;

      // when parsing macro parameters
      // skip comments but not spaces because
      // #define MYMACRO/*comments are allowed here*/()
      s->tok = OCC_TOK_EMPTY;
      if (occ_cont(s, OCC_NOSP)) if (occ_next(s) == -1) return -1;

      if (s->tok == OCC_TOK_LPAREN) {        
        while (1) {
          if (!occ_cont(s, OCC_NOLF)) { s->err = OCC_ERR_EXPECTED_RPAREN; return -1; }
          if (occ_next(s) == -1) return -1;
          if (s->tok == OCC_TOK_RPAREN) { s->tok = OCC_TOK_EMPTY; break; }

          // #define MYMACRO(...)
          if (s->tok == OCC_TOK_DOTS) {
            if (!occ_cont(s, OCC_NOLF)) { s->err = OCC_ERR_EXPECTED_RPAREN; return -1; }
            if (occ_next(s) == -1) return -1;
            if (s->tok != OCC_TOK_RPAREN) { s->err = OCC_ERR_EXPECTED_RPAREN; return -1; }
            s->tok = OCC_TOK_EMPTY; break;
          }

          // #define MYMACRO(x)
          if (s->tok == OCC_TOK_IDENT) {
            
          }

          s->err = OCC_ERR_INVALID_TOKEN_IN_MACRO_PARAM;
          return -1;
        }
      }

      if (s->tok == OCC_TOK_EMPTY)
        if (occ_cont(s, OCC_NOLF)) if (occ_next(s) == -1) return -1;

      // maybe empty
    }
    // if (occ_tokeq(s, "undef")) {};
    // if (occ_tokeq(s, "include")) {};
    // if (occ_tokeq(s, "include_next")) {};
    // if (occ_tokeq(s, "if")) {};
    // if (occ_tokeq(s, "ifdef")) {};
    // if (occ_tokeq(s, "ifndef")) {};
    // if (occ_tokeq(s, "else")) {};
    // if (occ_tokeq(s, "elif")) {};
    // if (occ_tokeq(s, "endif")) {};
    // if (s->tok == OCC_TOK_NUM) {}
    // if (occ_tokeq(s, "line")) {};
    // if (occ_tokeq(s, "error")) {};
    // if (occ_tokeq(s, "warning")) {};
    // if (occ_tokeq(s, "pragma")) {};

    s->err = OCC_ERR_INVALID_PP; return -1;
  }

  s->err = OCC_ERR_EMPTY; return -1;
}

int main() {
  printf("hi\n");
}
