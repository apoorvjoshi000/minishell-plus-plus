#ifndef MINISHELL_ALLOCATOR_H
#define MINISHELL_ALLOCATOR_H

#include <cstddef>
#include <cstdint>

namespace mish {

struct AllocStats {
    size_t arena_bytes;   // total region size
    size_t live_bytes;    // payload bytes currently handed out
    size_t free_bytes;    // payload bytes available in the free list
    size_t free_blocks;   // number of free blocks (fragmentation proxy)
    size_t largest_free;  // biggest single free block
    size_t allocations;   // lifetime allocate() calls
    size_t frees;         // lifetime deallocate() calls
};

// A from-scratch heap allocator: one mmap-backed arena carved into blocks
// with an explicit free list, first-fit placement, block splitting on
// allocate, and boundary-tag coalescing on free. This is the classic
// K&R / dlmalloc skeleton, written out so every line is defensible.
//
// It is deliberately a standalone object (not a global malloc override):
// the shell routes a few internal allocations through it and exposes a
// `meminfo` builtin so fragmentation can be observed before and after.
class FreeListAllocator {
public:
    explicit FreeListAllocator(size_t arena_bytes = 1u << 20); // 1 MiB default
    ~FreeListAllocator();

    FreeListAllocator(const FreeListAllocator &) = delete;
    FreeListAllocator &operator=(const FreeListAllocator &) = delete;

    // Returns nullptr if the arena cannot satisfy the request.
    void *allocate(size_t bytes);
    void deallocate(void *ptr);

    AllocStats stats() const;

private:
    struct Block; // defined in the .cpp

    uint8_t *arena_ = nullptr;
    size_t arena_bytes_ = 0;
    Block *free_head_ = nullptr;
    size_t allocations_ = 0;
    size_t frees_ = 0;

    static size_t header_size();
    void insert_free(Block *b);
    void coalesce();
};

} // namespace mish

#endif // MINISHELL_ALLOCATOR_H
