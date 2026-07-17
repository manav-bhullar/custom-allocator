#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#define CANARY_MAGIC 0xDEADC0DEBEEFCAFEULL

/**
 * struct block_meta
 * 
 * Purpose:
 * Header for each allocated or free block. Tracks the size, availability,
 * and forms a doubly-linked list of blocks for coalescing and tracking.
 * 
 * Complexity:
 * O(1) access to adjacent logical blocks via next/prev pointers.
 * 
 * Tradeoffs:
 * Adding `prev` pointer increases metadata overhead by 8 bytes per allocation
 * (on 64-bit systems) but makes backward coalescing O(1) instead of O(N).
 */
typedef struct block_meta {
    uint64_t canary;            // Magic value to detect metadata corruption
    size_t size;                // Size of the user data area
    bool is_free;               // True if the block is free
    struct block_meta *next;    // Next block in the heap (logical sequence)
    struct block_meta *prev;    // Previous block in the heap (logical sequence)
} block_meta_t;

// Alignment requirement (16 bytes for modern architectures)
#define ALIGNMENT 16
#define ALIGN(size) (((size) + (ALIGNMENT - 1)) & ~(ALIGNMENT - 1))

// Align metadata size to 16 bytes for general alignment rules
#define META_SIZE ALIGN(sizeof(block_meta_t))

// Core API declarations
void *my_malloc(size_t size);
void my_free(void *ptr);
void *my_calloc(size_t nelem, size_t elsize);
void *my_realloc(void *ptr, size_t size);

#endif // ALLOCATOR_H
