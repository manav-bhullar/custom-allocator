#include "allocator.h"
#include <unistd.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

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

// Stubs to allow compilation for step 1
void *my_malloc(size_t size) {
    if (size == 0) return NULL;
    
    // For now, always request from OS (First-fit logic comes in step 2)
    block_meta_t *block = request_memory_from_os(size);
    if (!block) {
        return NULL;
    }
    
    // Return pointer to the memory region immediately following the header
    return (void *)(block + 1);
}

void my_free(void *ptr) {
    (void)ptr;
    // Stubbed until step 2
}
