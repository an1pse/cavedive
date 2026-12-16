// The arenas, and what happens when there is no memory left.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "mem.h"
#include "probe.h"

// Runs the call in a child process, which must exit with EXIT_FAILURE and say why.
#define CHECK_FAILS(call) do { \
    int pipe_[2]; \
    CHECK(pipe(pipe_) == 0); \
    fflush(stdout); \
    pid_t child_ = fork(); \
    CHECK(child_ >= 0); \
    if (child_ == 0) { \
        dup2(pipe_[1], STDERR_FILENO); \
        (void)(call); \
        _exit(0); \
    } \
    close(pipe_[1]); \
    char said_[4096] = {0}; \
    size_t n_ = 0; \
    for (ssize_t got_; (got_ = read(pipe_[0], said_ + n_, sizeof said_ - 1 - n_)) > 0;) n_ += (size_t)got_; \
    close(pipe_[0]); \
    int status_ = 0; \
    waitpid(child_, &status_, 0); \
    CHECK(WIFEXITED(status_) && WEXITSTATUS(status_) == EXIT_FAILURE); \
    CHECK(strstr(said_, "Out of memory") != NULL); \
} while (0)

static void test_alloc(void) {
    arena a = {0};
    char *first = arena_alloc(&a, 1, 1), *second = arena_alloc(&a, 3, 5);
    CHECK_INT((uintptr_t)first % 16, 0); CHECK_INT((uintptr_t)second % 16, 0);
    CHECK(second >= first + 16);
    CHECK(arena_alloc(&a, 0, 8) != NULL);
    char *big = arena_alloc(&a, 5 << 20, 1); // more than any one block
    memset(big, 1, 5 << 20);
    first[0] = 7; CHECK_INT(big[0], 1); CHECK_INT(first[0], 7);
    CHECK(arena_reserved(&a) >= arena_used(&a));
}

static void test_scratch(void) {
    CHECK_INT(arena_used(&scratch), 0);
    arena_mark outer = scratch_begin();
    memset(arena_alloc(&scratch, 1000, 1), 0xff, 1000);
    size_t used = arena_used(&scratch);
    arena_mark inner = scratch_begin();
    arena_alloc(&scratch, 32 << 20, 1);
    scratch_end(inner);
    CHECK_INT(arena_used(&scratch), used);
    scratch_end(outer);
    CHECK_INT(arena_used(&scratch), 0);
    CHECK(arena_reserved(&scratch) <= SCRATCH_KEEP);

    arena_mark m = scratch_begin(); // memory used before comes back zeroed on request
    const char *z = arena_alloc_zeroed(&scratch, 1000, 1);
    for (int i = 0; i < 1000; ++i) CHECK_INT(z[i], 0);
    scratch_end(m);

    m = scratch_begin(); // small jobs reuse the block that was kept
    const void *p = arena_alloc(&scratch, 60000, 1);
    scratch_end(m);
    m = scratch_begin();
    CHECK(arena_alloc(&scratch, 60000, 1) == p);
    scratch_end(m);
}

static void test_realloc(void) {
    char *p = mem_realloc(NULL, 4);
    memcpy(p, "abc", 4);
    p = mem_realloc(p, 1 << 20);
    CHECK(strcmp(p, "abc") == 0);
    p = mem_realloc(p, 0); // realloc may return NULL for this, which isn't a failure
    CHECK(p != NULL);
    free(p);
}

static void test_failures(void) { // each runs in a child process
    CHECK_FAILS(arena_alloc(&permanent, SIZE_MAX / 2, 4)); // the product overflows
    CHECK_FAILS(arena_alloc(&permanent, SIZE_MAX - 8, 1)); // the padding or the block's header overflows
    CHECK_FAILS(arena_alloc(&permanent, SIZE_MAX / 4, 1)); // the heap refuses
    CHECK_FAILS(mem_realloc(NULL, SIZE_MAX / 4));
}

int main(void) {
    test_alloc();
    test_scratch();
    test_realloc();
    test_failures();
    PROBE_END();
}
