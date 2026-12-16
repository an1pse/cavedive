#ifndef MEM_H
#define MEM_H

// Where memory comes from. Nothing here returns NULL: when there is no memory left, the program says so and exits.
#include <stddef.h>

#define SCRATCH_KEEP ((size_t)1 << 20) // the most memory scratch holds on to while it is empty

typedef struct arena_block arena_block;
typedef struct { arena_block *current; } arena; // a chain of blocks, newest first; {0} is an empty arena
typedef struct { arena_block *block; size_t used; } arena_mark;

extern arena permanent; // kept until the program ends
extern arena scratch;   // for work that ends in the function that began it: between scratch_begin and scratch_end

extern void *arena_alloc(arena *a, size_t count, size_t size); // 16-byte aligned, not zeroed, never NULL
extern void *arena_alloc_zeroed(arena *a, size_t count, size_t size);
extern size_t arena_used(const arena *a);     // bytes handed out, padding included
extern size_t arena_reserved(const arena *a); // bytes held from the heap for them
extern arena_mark scratch_begin(void);
extern void scratch_end(arena_mark mark); // gives back everything allocated since; pairs may nest

extern void *mem_realloc(void *p, size_t bytes); // realloc that never returns NULL
_Noreturn extern void mem_fail(size_t bytes);    // says how much memory couldn't be had, and exits

#endif // MEM_H
