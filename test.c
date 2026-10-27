#include "oclisp.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <unistd.h>

void test_ls() {
  list_t list = prs_ls_new(sizeof(uint64_t));
  for (uint64_t i = 0; i < 4096; i++) {
    prs_ls_insert(&list, &i);
    assert(*(uint64_t *)prs_ls_get(&list, i) == i);
  }
  for (uint64_t i = 0; i < 4096; i++) {
    assert(*(uint64_t *)prs_ls_get(&list, i) == i);
  }
  prs_ls_free(&list);
}

void test_pgls() {
  pgls_t list = pgls_new();
  for (uint64_t i = 0; i < 4096; i++) {
    uint64_t *ptr = pgls_alloc(&list, &i, sizeof(uint64_t));
    assert(*ptr == i);
  }
  pgls_free(&list);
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
  
  printf("test_ls\n");
  test_ls();
  printf("test_pgls\n");
  test_pgls();
  printf("test_arrlist\n");
  test_arrlist();
  printf("test_intern\n");
  test_intern();
  printf("test_ast_pool\n");
  test_ast_pool();

  printf("done\n");
}
