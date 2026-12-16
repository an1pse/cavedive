#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mem.h"

#define ALIGNMENT 16

struct arena_block {
    arena_block *older;
    size_t size; // from the heap, this header included
    size_t used; // after the header
};

// The header's size, rounded up so that what follows it is aligned as malloc's result is.
#define HEADER ((sizeof(arena_block) + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT)
#define BLOCK_SIZE SCRATCH_KEEP // of any block that isn't made for one larger allocation

arena permanent, scratch;

// Doesn't save the game: the save on disk is whole, and writing another would need memory.
_Noreturn extern void mem_fail(size_t bytes) {
    fprintf(stderr, "Out of memory: couldn't get %zu bytes\n", bytes);
    exit(EXIT_FAILURE);
}

extern void *mem_realloc(void *p, size_t bytes) {
    void *moved = realloc(p, bytes ? bytes : 1); // for 0 bytes, realloc may return NULL without having failed
    if (!moved) mem_fail(bytes);
    return moved;
}

extern void *arena_alloc(arena *a, size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) mem_fail(SIZE_MAX);
    size_t bytes = count * size;
    if (bytes > SIZE_MAX - HEADER - ALIGNMENT) mem_fail(SIZE_MAX);
    bytes = (bytes + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;

    arena_block *b = a->current;
    if (!b || bytes > b->size - HEADER - b->used) {
        size_t block_size = HEADER + bytes > BLOCK_SIZE ? HEADER + bytes : BLOCK_SIZE;
        b = malloc(block_size);
        if (!b) mem_fail(block_size);
        *b = (arena_block){ .older = a->current, .size = block_size };
        a->current = b;
    }
    void *p = (char *)b + HEADER + b->used;
    b->used += bytes;
    return p;
}

extern void *arena_alloc_zeroed(arena *a, size_t count, size_t size) {
    void *p = arena_alloc(a, count, size);
    return memset(p, 0, count * size);
}

extern size_t arena_used(const arena *a) {
    size_t sum = 0;
    for (const arena_block *b = a->current; b; b = b->older) sum += b->used;
    return sum;
}

extern size_t arena_reserved(const arena *a) {
    size_t sum = 0;
    for (const arena_block *b = a->current; b; b = b->older) sum += b->size;
    return sum;
}

extern arena_mark scratch_begin(void) {
    arena_block *b = scratch.current;
    return (arena_mark){ .block = b, .used = b ? b->used : 0 };
}

extern void scratch_end(arena_mark mark) {
    while (scratch.current != mark.block) {
        arena_block *b = scratch.current;
        // Everything goes. An ordinary block stays for the next job, so that small ones don't touch the heap.
        if (!b->older && b->size <= SCRATCH_KEEP) {
            b->used = 0;
            return;
        }
        scratch.current = b->older;
        free(b);
    }
    if (mark.block) mark.block->used = mark.used;
}
