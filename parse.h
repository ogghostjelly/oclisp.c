#ifndef H_PARSE
#define H_PARSE
#include "bump.h"
#include "intern.h"
#include "tokenize.h"

err_t parse(bump_t *ally, tokenizer_t *t, intern_t *intern, ast_t *ast);

ast_t ast_create(loc_t loc, type_t tag, uint64_t md, void *ptr);
#endif // H_PARSE