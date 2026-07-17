#include "allocator.h"
#include <unistd.h>
#include <assert.h>
#include <stdint.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>

#if defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define ASAN_ENABLED 1
#  endif
#elif defined(__SANITIZE_ADDRESS__)
#  define ASAN_ENABLED 1
#endif

#ifdef ASAN_ENABLED
#include <sanitizer/asan_interface.h>
#else
#define ASAN_POISON_MEMORY_REGION(addr, size)
#define ASAN_UNPOISON_MEMORY_REGION(addr, size)
#endif

#ifdef USE_FINE_LOCKS
// Fine-grained locks
static pthread_mutex_t bin_locks[10] = {
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER
};
static pthread_mutex_t sbrk_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t layout_lock = PTHREAD_MUTEX_INITIALIZER;

#define LOCK_BIN(idx) pthread_mutex_lock(&bin_locks[idx])
#define UNLOCK_BIN(idx) pthread_mutex_unlock(&bin_locks[idx])
#define LOCK_LAYOUT() pthread_mutex_lock(&layout_lock)
#define UNLOCK_LAYOUT() pthread_mutex_unlock(&layout_lock)
#define LOCK_SBRK() pthread_mutex_lock(&sbrk_lock)
#define UNLOCK_SBRK() pthread_mutex_unlock(&sbrk_lock)
#define API_LOCK() do {} while(0)
#define API_UNLOCK() do {} while(0)

#else
// Coarse global lock
static pthread_mutex_t global_malloc_lock = PTHREAD_MUTEX_INITIALIZER;

#define LOCK_BIN(idx) do {} while(0)
#define UNLOCK_BIN(idx) do {} while(0)
#define LOCK_LAYOUT() do {} while(0)
#define UNLOCK_LAYOUT() do {} while(0)
#define LOCK_SBRK() do {} while(0)
#define UNLOCK_SBRK() do {} while(0)
#define API_LOCK() pthread_mutex_lock(&global_malloc_lock)
#define API_UNLOCK() pthread_mutex_unlock(&global_malloc_lock)

#endif

// Global variables for the physical heap list
static block_meta_t *global_base = NULL;
static block_meta_t *global_tail = NULL;

/* 
 * Segregated Free Lists
 * We use powers of 2 for size classes: 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, >4096
 */
#define NUM_BINS 10
#define MIN_ALLOC_SIZE 16

static block_meta_t *bins[NUM_BINS] = {NULL};

// Explicit free list pointers overlaid on free user memory
typedef struct free_meta {
    block_meta_t *next_free;
    block_meta_t *prev_free;
} free_meta_t;

static inline int get_bin_index(size_t size) {
    size_t s = MIN_ALLOC_SIZE;
    for (int i = 0; i < NUM_BINS - 1; i++) {
        if (size <= s) return i;
        s *= 2;
    }
    return NUM_BINS - 1;
}

static void add_to_bin(block_meta_t *block) {
    int idx = get_bin_index(block->size);
    LOCK_BIN(idx);
    free_meta_t *fm = (free_meta_t *)(block + 1);
    fm->next_free = bins[idx];
    fm->prev_free = NULL;
    if (bins[idx]) {
        free_meta_t *old_head_fm = (free_meta_t *)(bins[idx] + 1);
        old_head_fm->prev_free = block;
    }
    bins[idx] = block;
    block->is_free = true;
    UNLOCK_BIN(idx);
}

static bool try_remove_from_bin(block_meta_t *block) {
    int idx = get_bin_index(block->size);
    LOCK_BIN(idx);
    if (!block->is_free) {
        UNLOCK_BIN(idx);
        return false;
    }
    block->is_free = false;
    free_meta_t *fm = (free_meta_t *)(block + 1);
    
    if (fm->prev_free) {
        free_meta_t *prev_fm = (free_meta_t *)(fm->prev_free + 1);
        prev_fm->next_free = fm->next_free;
    } else {
        bins[idx] = fm->next_free;
    }
    
    if (fm->next_free) {
        free_meta_t *next_fm = (free_meta_t *)(fm->next_free + 1);
        next_fm->prev_free = fm->prev_free;
    }
    UNLOCK_BIN(idx);
    return true;
}

/**
 * request_memory_from_os
 * 
 * Purpose:
 * When the allocator cannot find a suitable free block, it must request
 * more memory from the operating system. We use sbrk() to move the program break.
 * 
 * Complexity:
 * O(1) from the perspective of our code, but sbrk() itself involves a system
 * call (context switch) which is expensive.
 * 
 * Tradeoffs:
 * sbrk() is thread-unsafe and generally considered deprecated on modern systems 
 * (including macOS) in favor of mmap(). We use it here to demonstrate classic 
 * allocator design before moving to more robust mmap()-based designs in a 
 * production environment.
 * 
 * Common failure modes:
 * sbrk() can fail if the system is out of memory or rlimit is reached, 
 * returning (void*)-1. We must handle this gracefully.
 */
static block_meta_t *request_memory_from_os(size_t size) {
    // Current program break (end of heap)
    LOCK_LAYOUT();
    void *request = sbrk(0);
    size_t total_size = size + META_SIZE;
    void *result = sbrk(total_size);
    UNLOCK_SBRK();
    
    if (result == (void*) -1) {
        return NULL; // sbrk failed
    }

    assert(result == request); // Ensure sbrk returned the previous break

    block_meta_t *block = (block_meta_t *)request;
    block->canary = CANARY_MAGIC;
    block->size = size;
    block->next = NULL;
    
    LOCK_LAYOUT();
    block->is_free = false; // Protected by LAYOUT lock
    block->prev = global_tail;
    if (global_tail) {
        global_tail->next = block;
    }
    
    global_tail = block;
    
    if (global_base == NULL) {
        global_base = block;
    }
    UNLOCK_LAYOUT();

    return block;
}

/**
 * find_and_remove_free_block
 * 
 * Purpose:
 * Atomically finds and removes a suitable free block from the bins.
 */
static block_meta_t *find_and_remove_free_block(size_t size) {
    int start_idx = get_bin_index(size);
    
    for (int i = start_idx; i < NUM_BINS; i++) {
        LOCK_BIN(i);
        block_meta_t *current = bins[i];
        while (current) {
            if (current->size >= size) {
                // Remove inline to avoid lock dropping race conditions
                free_meta_t *fm = (free_meta_t *)(current + 1);
                if (fm->prev_free) {
                    free_meta_t *prev_fm = (free_meta_t *)(fm->prev_free + 1);
                    prev_fm->next_free = fm->next_free;
                } else {
                    bins[i] = fm->next_free;
                }
                if (fm->next_free) {
                    free_meta_t *next_fm = (free_meta_t *)(fm->next_free + 1);
                    next_fm->prev_free = fm->prev_free;
                }
                current->is_free = false; // Protected by BIN lock
                UNLOCK_BIN(i);
                return current;
            }
            free_meta_t *fm = (free_meta_t *)(current + 1);
            current = fm->next_free;
        }
        UNLOCK_BIN(i);
    }
    return NULL;
}

/**
 * get_block_ptr
 * 
 * Purpose:
 * Given a user pointer, returns the pointer to its metadata header.
 */
static block_meta_t *get_block_ptr(void *ptr) {
    return (block_meta_t *)ptr - 1;
}

/**
 * split_block
 * 
 * Purpose:
 * When a free block is found that is significantly larger than the requested 
 * size, we split it into two blocks. The first block is allocated to the user,
 * and the second block remains free to satisfy future allocations.
 * 
 * Complexity:
 * O(1) - mere pointer arithmetic and linked list insertion.
 * 
 * Tradeoffs:
 * Splitting reduces internal fragmentation at the cost of slightly increasing 
 * the number of blocks (and thus metadata overhead) in the list.
 */
static void split_block(block_meta_t *block, size_t size) {
    // Check if the remaining space is large enough to hold metadata + minimal data
    if (block->size <= size + META_SIZE) {
        return;
    }
    
    LOCK_LAYOUT();
    // Create new block immediately after the requested size
    block_meta_t *new_block = (block_meta_t *)((uint8_t *)(block + 1) + size);
    
    new_block->canary = CANARY_MAGIC;
    new_block->size = block->size - size - META_SIZE;
    new_block->next = block->next;
    new_block->prev = block;
    
    if (new_block->next) {
        new_block->next->prev = new_block;
    } else {
        global_tail = new_block; // Update global tail if we split the last block
    }
    
    block->next = new_block;
    block->size = size;
    UNLOCK_LAYOUT();
    
    add_to_bin(new_block); // The new block is free, add it to bins
}

static void *malloc_internal(size_t size) {
    if (size == 0) return NULL;
    
    size = ALIGN(size);
    if (size < MIN_ALLOC_SIZE) {
        size = MIN_ALLOC_SIZE; // Ensure space for free_meta_t
    }
    
    // Attempt to find an existing free block first
    block_meta_t *block = find_and_remove_free_block(size);
    if (block) {
        
        split_block(block, size);
    } else {
        // If no free block found, request memory from the OS
        block = request_memory_from_os(size);
        if (!block) {
            return NULL;
        }
    }
    
    // Unpoison the entire user area so the user can use it
    ASAN_UNPOISON_MEMORY_REGION((block + 1), block->size);
    
    // Return pointer to the memory region immediately following the header
    return (void *)(block + 1);
}

/**
 * coalesce_block
 * 
 * Purpose:
 * Merges adjacent free blocks in the heap into a single larger block. 
 * This mitigates external fragmentation.
 * 
 * Complexity:
 * O(1) time because we maintain doubly-linked pointers to neighbors.
 * 
 * Tradeoffs:
 * Coalescing eagerly on every free() keeps the heap as unfragmented as possible 
 * but adds slight overhead to every my_free() call compared to deferred coalescing.
 */
/**
 * check_canary
 * 
 * Purpose:
 * Validates the magic value embedded in the block header. If this value
 * is corrupted, it indicates a heap buffer overflow (underflow) or wild pointer write.
 */
static void check_canary(block_meta_t *block) {
    if (block->canary != CANARY_MAGIC) {
        fprintf(stderr, "FATAL: Heap metadata corruption detected (invalid canary) on block %p!\n", (void*)block);
        assert(block->canary == CANARY_MAGIC);
    }
}

#ifndef USE_FINE_LOCKS
static void coalesce_block(block_meta_t *block) {
    if (!block) return;
    
    check_canary(block);
    
    LOCK_LAYOUT();
    // Coalesce with next block if free
    if (block->next && block->next->is_free) {
        if (try_remove_from_bin(block->next)) {
            block->size += META_SIZE + block->next->size;
            block->next = block->next->next;
            if (block->next) {
                block->next->prev = block;
            } else {
                global_tail = block; // Update global tail
            }
        }
    }
    
    // Coalesce with previous block if free
    if (block->prev && block->prev->is_free) {
        if (try_remove_from_bin(block->prev)) {
            block->prev->size += META_SIZE + block->size;
            block->prev->next = block->next;
            if (block->next) {
                block->next->prev = block->prev;
            } else {
                global_tail = block->prev; // Update global tail
            }
            block = block->prev; // block is now the merged previous block
        }
    }
    UNLOCK_LAYOUT();
    
    // Finally, add the coalesced block back to the appropriate bin
    add_to_bin(block);
}
#endif

static void free_internal(void *ptr) {
    if (!ptr) {
        return;
    }
    
    // Retrieve metadata and mark as free
    block_meta_t *block = get_block_ptr(ptr);
    
    // Check integrity before operating on metadata
    check_canary(block);
    
    // Explicit double-free detection
    if (block->is_free) {
        fprintf(stderr, "FATAL: Double-free detected on pointer %p\n", ptr);
        assert(block->is_free == false);
    }
    
    
    
    // Poison the user region so ASan catches use-after-free.
    // We leave the first sizeof(free_meta_t) bytes unpoisoned because 
    // our free lists use that space to store pointers.
    size_t poison_size = block->size - sizeof(free_meta_t);
    if (poison_size > 0) {
        ASAN_POISON_MEMORY_REGION((char *)(block + 1) + sizeof(free_meta_t), poison_size);
    }
    
#ifndef USE_FINE_LOCKS
    coalesce_block(block);
#else
    add_to_bin(block);
#endif
}

static void *calloc_internal(size_t nelem, size_t elsize) {
    if (nelem == 0 || elsize == 0) return NULL;
    
    // Check for overflow
    if (nelem > SIZE_MAX / elsize) {
        return NULL; // Overflow would occur
    }
    
    size_t total_size = nelem * elsize;
    void *ptr = malloc_internal(total_size);
    if (ptr) {
        memset(ptr, 0, total_size); // calloc zero-initializes memory
    }
    return ptr;
}

/**
 * realloc_internal
 * 
 * Purpose:
 * Resizes an existing allocation. 
 * 
 * Strategy:
 * 1. If ptr is NULL, behaves like malloc(size).
 * 2. If size is 0, behaves like free(ptr) and returns NULL.
 * 3. Checks if current block is large enough (possibly splitting).
 * 4. Checks if adjacent next block is free and coalescing provides enough space (in-place expansion).
 * 5. Otherwise, allocates new memory, copies data, and frees old block.
 */
static void *realloc_internal(void *ptr, size_t size) {
    if (!ptr) {
        return malloc_internal(size);
    }
    
    if (size == 0) {
        free_internal(ptr);
        return NULL;
    }
    
    block_meta_t *block = get_block_ptr(ptr);
    check_canary(block);
    
    size_t aligned_size = ALIGN(size);
    
    // 1. Current block is large enough
    if (block->size >= aligned_size) {
        split_block(block, aligned_size);
        return ptr;
    }
    
    // 2. Try in-place expansion by absorbing the next free block
    LOCK_LAYOUT();
    if (block->next && block->next->is_free && 
        (block->size + META_SIZE + block->next->size) >= aligned_size) {
        
        if (try_remove_from_bin(block->next)) {
            block->size += META_SIZE + block->next->size;
            block->next = block->next->next;
            if (block->next) {
                block->next->prev = block;
            } else {
                global_tail = block;
            }
            UNLOCK_LAYOUT();
            
            split_block(block, aligned_size);
            return ptr;
        }
    }
    UNLOCK_LAYOUT();
    
    // 3. Must allocate new block, copy data, and free old block
    void *new_ptr = malloc_internal(size);
    if (!new_ptr) {
        return NULL;
    }
    
    memcpy(new_ptr, ptr, block->size); // We only copy up to old size
    free_internal(ptr);
    
    return new_ptr;
}

// -----------------------------------------------------------------------------
// Public Thread-Safe API
// -----------------------------------------------------------------------------

void *my_malloc(size_t size) {
    API_LOCK();
    void *ptr = malloc_internal(size);
    API_UNLOCK();
    return ptr;
}

void my_free(void *ptr) {
    API_LOCK();
    free_internal(ptr);
    API_UNLOCK();
}

void *my_calloc(size_t nelem, size_t elsize) {
    API_LOCK();
    void *ptr = calloc_internal(nelem, elsize);
    API_UNLOCK();
    return ptr;
}

void *my_realloc(void *ptr, size_t size) {
    API_LOCK();
    void *new_ptr = realloc_internal(ptr, size);
    API_UNLOCK();
    return new_ptr;
}
