#include "allocator.h"

#include <sys/mman.h>
#include <cstring>

namespace mish {

namespace {
constexpr size_t kAlign = 16;
size_t align_up(size_t n) { return (n + kAlign - 1) & ~(kAlign - 1); }
} // namespace

// Block header sits immediately before each payload. Blocks are laid out
// contiguously in the arena, so the physical successor of a block is found
// by stepping over its header + payload. The free list threads only the
// free blocks together for first-fit search.
struct FreeListAllocator::Block {
    size_t size;  // payload bytes (excludes this header)
    bool free;
    Block *fnext; // next free block (valid only when free)
    Block *fprev;
};

size_t FreeListAllocator::header_size() { return align_up(sizeof(Block)); }

FreeListAllocator::FreeListAllocator(size_t arena_bytes) {
    arena_bytes_ = align_up(arena_bytes);
    arena_ = static_cast<uint8_t *>(mmap(nullptr, arena_bytes_,
                                         PROT_READ | PROT_WRITE,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (arena_ == MAP_FAILED) { arena_ = nullptr; arena_bytes_ = 0; return; }

    Block *b = reinterpret_cast<Block *>(arena_);
    b->size = arena_bytes_ - header_size();
    b->free = true;
    b->fnext = b->fprev = nullptr;
    free_head_ = b;
}

FreeListAllocator::~FreeListAllocator() {
    if (arena_) munmap(arena_, arena_bytes_);
}

void FreeListAllocator::insert_free(Block *b) {
    b->free = true;
    b->fnext = free_head_;
    b->fprev = nullptr;
    if (free_head_) free_head_->fprev = b;
    free_head_ = b;
}

void *FreeListAllocator::allocate(size_t bytes) {
    if (!arena_) return nullptr;
    size_t need = align_up(bytes == 0 ? 1 : bytes);

    // First-fit scan of the free list.
    Block *b = free_head_;
    while (b && b->size < need) b = b->fnext;
    if (!b) return nullptr;

    // Unlink b from the free list.
    if (b->fprev) b->fprev->fnext = b->fnext; else free_head_ = b->fnext;
    if (b->fnext) b->fnext->fprev = b->fprev;

    // Split if the leftover can hold a header plus a minimal payload.
    if (b->size >= need + header_size() + kAlign) {
        uint8_t *split_at = reinterpret_cast<uint8_t *>(b) + header_size() + need;
        Block *rest = reinterpret_cast<Block *>(split_at);
        rest->size = b->size - need - header_size();
        b->size = need;
        insert_free(rest);
    }

    b->free = false;
    ++allocations_;
    return reinterpret_cast<uint8_t *>(b) + header_size();
}

void FreeListAllocator::deallocate(void *ptr) {
    if (!ptr || !arena_) return;
    Block *b = reinterpret_cast<Block *>(static_cast<uint8_t *>(ptr) - header_size());
    insert_free(b);
    ++frees_;
    coalesce();
}

// Walk the arena physically, merging runs of adjacent free blocks, then
// rebuild the free list from the survivors. O(n) in block count but trivially
// correct, which is the point for a teaching allocator.
void FreeListAllocator::coalesce() {
    free_head_ = nullptr;
    uint8_t *p = arena_;
    uint8_t *end = arena_ + arena_bytes_;

    while (p < end) {
        Block *b = reinterpret_cast<Block *>(p);
        if (b->free) {
            // Absorb every immediately-following free block.
            uint8_t *q = p + header_size() + b->size;
            while (q < end) {
                Block *nb = reinterpret_cast<Block *>(q);
                if (!nb->free) break;
                b->size += header_size() + nb->size;
                q = p + header_size() + b->size;
            }
            // Re-thread the merged block into the free list.
            b->fnext = free_head_;
            b->fprev = nullptr;
            if (free_head_) free_head_->fprev = b;
            free_head_ = b;
        }
        p += header_size() + b->size;
    }
}

AllocStats FreeListAllocator::stats() const {
    AllocStats s{};
    s.arena_bytes = arena_bytes_;
    s.allocations = allocations_;
    s.frees = frees_;
    if (!arena_) return s;

    uint8_t *p = arena_;
    uint8_t *end = arena_ + arena_bytes_;
    while (p < end) {
        Block *b = reinterpret_cast<Block *>(p);
        if (b->free) {
            s.free_bytes += b->size;
            ++s.free_blocks;
            if (b->size > s.largest_free) s.largest_free = b->size;
        } else {
            s.live_bytes += b->size;
        }
        p += header_size() + b->size;
    }
    return s;
}

} // namespace mish
