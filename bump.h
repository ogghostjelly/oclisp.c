// A bump allocator composed of a linked list of pages.
// If a page is exhausted another one is malloc'ed and cons'ed to the list.
// The bump allocator works well with many small allocations but not so well
// with many large allocations.

#ifndef H_BUMP
#define H_BUMP
#include <stddef.h>

struct BumpAlly;
struct BumpPage;

typedef struct BumpPage {
    size_t page_size;
    struct BumpPage *next;
    char rest[];
} bump_page_t;

#define DEFAULT_PAGE_SIZE (4096 - sizeof(bump_page_t))

typedef struct BumpAlly {
    bump_page_t *first;
    char *next_free;
} bump_t;

bump_t bump_create();

void *bump_malloc(bump_t *ally, size_t size);

void *bump_calloc(bump_t *ally, size_t nmemb, size_t size);

void bump_free(bump_t *ally);
#endif // H_BUMP