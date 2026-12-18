/* SPDX-License-Identifier: MPL-2.0 */
/* Link only with an SDK built with tests/fixtures/allocation_guard.h.
   Single-threaded. Count engine requests, excluding allocator overhead.
   The fixture and caller-owned storage are compiled without interception. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef union {
    max_align_t align;
    size_t size;
} header_t;

static size_t calls, live, baseline, peak;

void *maelys_test_realloc(void *ptr, size_t size) {
    if (size > SIZE_MAX - sizeof(header_t))
        abort();
    header_t *old = ptr ? (header_t *)ptr - 1 : NULL;
    size_t prior = old ? old->size : 0;
    header_t *block = realloc(old, sizeof(header_t) + size);
    if (!block)
        abort();
    calls++;
    block->size = size;
    live = live - prior + size;
    if (live > peak)
        peak = live;
    return block + 1;
}
void *maelys_test_malloc(size_t size) {
    return maelys_test_realloc(NULL, size);
}
void *maelys_test_calloc(size_t count, size_t size) {
    if (count && size > SIZE_MAX / count)
        abort();
    return memset(maelys_test_malloc(count * size), 0, count * size);
}
void maelys_test_free(void *ptr) {
    if (!ptr)
        return;
    header_t *block = (header_t *)ptr - 1;
    live -= block->size;
    free(block);
}
void *maelys_test_memset(void *p, int c, size_t n) {
    return memset(p, c, n);
}

void allocation_start(void) {
    calls = 0;
    baseline = peak = live;
}
void allocation_end(const char *stage, int forbid) {
    fprintf(stderr, "alloc,%s,%zu,%zu,%zu,%zu\n", stage, calls, baseline, peak, live);
    if (forbid && (calls || baseline != live))
        abort();
}
