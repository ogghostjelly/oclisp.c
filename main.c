#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include "oclisp.h"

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
