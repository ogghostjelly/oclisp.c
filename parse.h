#ifndef H_PARSE
#define H_PARSE
#include "bump.h"
#include "common.h"
#include "intern.h"
#include "tokenize.h"

err_t parse(bump_t *ally, tokenizer_t *t, intern_t *intern, ast_wl_t *ast);

#endif // H_PARSE