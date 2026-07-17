#include "allocator.h"
#include <unistd.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Global variables for the heap list
static block_meta_t *global_base = NULL;
static block_meta_t *global_tail = NULL;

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
    void *request = sbrk(0);
    
    // We request space for the metadata + the user's requested size
    size_t total_size = size + META_SIZE;
    
    // Attempt to move the program break
    void *result = sbrk(total_size);
    if (result == (void*) -1) {
        return NULL; // sbrk failed
    }

    assert(result == request); // Ensure sbrk returned the previous break

    block_meta_t *block = (block_meta_t *)request;
    block->size = size;
    block->is_free = false;
    block->next = NULL;
    block->prev = global_tail;

    if (global_tail) {
        global_tail->next = block;
    }
    
    global_tail = block;
    
    if (global_base == NULL) {
        global_base = block;
    }

    return block;
}

/**
 * find_free_block
 * 
 * Purpose:
 * Scans the global list of allocated/free blocks to find the first block 
 * that is marked as free and is large enough to satisfy the requested size.
 * 
 * Complexity:
 * O(n) where n is the total number of blocks in the heap.
 * 
 * Tradeoffs:
 * First-fit is faster than best-fit on average because it stops searching 
 * immediately, but can lead to worse fragmentation over time.
 */
static block_meta_t *find_free_block(size_t size) {
    block_meta_t *current = global_base;
    while (current) {
        if (current->is_free && current->size >= size) {
            return current;
        }
        current = current->next;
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
    
    // Create new block immediately after the requested size
    block_meta_t *new_block = (block_meta_t *)((uint8_t *)(block + 1) + size);
    
    new_block->size = block->size - size - META_SIZE;
    new_block->is_free = true;
    new_block->next = block->next;
    new_block->prev = block;
    
    if (new_block->next) {
        new_block->next->prev = new_block;
    } else {
        global_tail = new_block; // Update global tail if we split the last block
    }
    
    block->next = new_block;
    block->size = size;
}

void *my_malloc(size_t size) {
    if (size == 0) return NULL;
    
    size = ALIGN(size);
    
    // Attempt to find an existing free block first
    block_meta_t *block = find_free_block(size);
    if (block) {
        block->is_free = false;
        split_block(block, size);
    } else {
        // If no free block found, request memory from the OS
        block = request_memory_from_os(size);
        if (!block) {
            return NULL;
        }
    }
    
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
static void coalesce_block(block_meta_t *block) {
    if (!block) return;
    
    // Coalesce with next block if free
    if (block->next && block->next->is_free) {
        block->size += META_SIZE + block->next->size;
        block->next = block->next->next;
        if (block->next) {
            block->next->prev = block;
        } else {
            global_tail = block; // Update global tail
        }
    }
    
    // Coalesce with previous block if free
    if (block->prev && block->prev->is_free) {
        block->prev->size += META_SIZE + block->size;
        block->prev->next = block->next;
        if (block->next) {
            block->next->prev = block->prev;
        } else {
            global_tail = block->prev; // Update global tail
        }
    }
}

void my_free(void *ptr) {
    if (!ptr) {
        return;
    }
    
    // Retrieve metadata and mark as free
    block_meta_t *block = get_block_ptr(ptr);
    assert(block->is_free == false); // Basic double-free detection mechanism
    block->is_free = true;
    
    coalesce_block(block);
}

void *my_calloc(size_t nelem, size_t elsize) {
    if (nelem == 0 || elsize == 0) return NULL;
    
    // Check for overflow
    if (nelem > SIZE_MAX / elsize) {
        return NULL; // Overflow would occur
    }
    
    size_t total_size = nelem * elsize;
    void *ptr = my_malloc(total_size);
    if (ptr) {
        memset(ptr, 0, total_size); // calloc zero-initializes memory
    }
    return ptr;
}

/**
 * my_realloc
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
void *my_realloc(void *ptr, size_t size) {
    if (!ptr) {
        return my_malloc(size);
    }
    
    if (size == 0) {
        my_free(ptr);
        return NULL;
    }
    
    block_meta_t *block = get_block_ptr(ptr);
    size_t aligned_size = ALIGN(size);
    
    // 1. Current block is large enough
    if (block->size >= aligned_size) {
        split_block(block, aligned_size);
        return ptr;
    }
    
    // 2. Try in-place expansion by absorbing the next free block
    if (block->next && block->next->is_free && 
        (block->size + META_SIZE + block->next->size) >= aligned_size) {
        
        block->size += META_SIZE + block->next->size;
        block->next = block->next->next;
        if (block->next) {
            block->next->prev = block;
        } else {
            global_tail = block;
        }
        
        split_block(block, aligned_size);
        return ptr;
    }
    
    // 3. Must allocate new block, copy data, and free old block
    void *new_ptr = my_malloc(size);
    if (!new_ptr) {
        return NULL;
    }
    
    memcpy(new_ptr, ptr, block->size); // We only copy up to old size
    my_free(ptr);
    
    return new_ptr;
}
