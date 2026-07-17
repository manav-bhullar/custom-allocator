#ifndef WORKLOAD_GEN_H
#define WORKLOAD_GEN_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>

#define NUM_OPS 100000
#define MAX_PTRS 10000

typedef enum {
    OP_MALLOC,
    OP_FREE,
    OP_REALLOC
} op_type_t;

typedef struct {
    op_type_t type;
    size_t size;
    int ptr_idx; // Index in the pointer array
} bench_op_t;

// A simple deterministic PRNG so both allocators get the exact same workload
static uint32_t state = 123456789;
static uint32_t xorshift32(void) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static inline void generate_workload(bench_op_t *ops, int num_ops) {
    int active_ptrs = 0;
    
    for (int i = 0; i < num_ops; i++) {
        // Decide operation type
        int r = xorshift32() % 100;
        
        if (r < 60 || active_ptrs == 0) { // 60% malloc
            ops[i].type = OP_MALLOC;
            
            // Bias towards small allocations, occasionally large
            int size_r = xorshift32() % 100;
            if (size_r < 80) ops[i].size = (xorshift32() % 128) + 8;
            else if (size_r < 95) ops[i].size = (xorshift32() % 1024) + 128;
            else ops[i].size = (xorshift32() % (1024 * 64)) + 1024;
            
            ops[i].ptr_idx = active_ptrs < MAX_PTRS ? active_ptrs++ : (xorshift32() % MAX_PTRS);
        } else if (r < 90) { // 30% free
            ops[i].type = OP_FREE;
            ops[i].ptr_idx = xorshift32() % active_ptrs;
        } else { // 10% realloc
            ops[i].type = OP_REALLOC;
            ops[i].size = (xorshift32() % 512) + 16;
            ops[i].ptr_idx = xorshift32() % active_ptrs;
        }
    }
}

#endif // WORKLOAD_GEN_H
