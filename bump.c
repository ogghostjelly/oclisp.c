#include "bump.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bump_new_page(bump_t *ally, size_t size)
{
    if (size < DEFAULT_PAGE_SIZE) size = DEFAULT_PAGE_SIZE;
    // include space for the bump page header.
    size += sizeof(bump_page_t);

    bump_page_t *page = malloc(size);
    page->page_size = size - sizeof(bump_page_t);
    page->next = ally->first;
    ally->first = page;
    ally->next_free = page->rest;
}

bump_t bump_create() { return (bump_t){NULL, NULL}; }

void *bump_malloc(bump_t *ally, size_t size)
{
    if (ally->first == NULL) {
        bump_new_page(ally, size);
    } else {
        size_t space_left
            = ally->first->page_size - (ally->next_free - ally->first->rest);
        if (space_left < size) {
            bump_new_page(ally, size);
        }
    }

    void *ptr = ally->next_free;
    ally->next_free += size;

    return ptr;
}

void *bump_calloc(bump_t *ally, size_t nmemb, size_t size)
{
    void *ptr = bump_malloc(ally, nmemb * size);
    memset(ptr, 0, size * nmemb);
    return ptr;
}

void bump_free(bump_t *ally)
{
    bump_page_t *page = ally->first;
    while (page != NULL) {
        bump_page_t *next = page->next;
        free(page);
        page = next;
    }
}