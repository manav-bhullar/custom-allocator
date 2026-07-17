#include "../src/allocator.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>

#define NUM_ALLOCS 1000

void test_stress_alloc_free(void) {
    printf("Running test_stress_alloc_free...\n");
    void *ptrs[NUM_ALLOCS];
    
    // Allocate
    for (int i = 0; i < NUM_ALLOCS; i++) {
        ptrs[i] = my_malloc((i % 128) + 16);
        assert(ptrs[i] != NULL);
    }
    
    // Free every alternate
    for (int i = 0; i < NUM_ALLOCS; i += 2) {
        my_free(ptrs[i]);
    }
    
    // Reallocate
    for (int i = 0; i < NUM_ALLOCS; i += 2) {
        ptrs[i] = my_malloc((i % 64) + 8);
        assert(ptrs[i] != NULL);
    }
    
    // Free remaining
    for (int i = 0; i < NUM_ALLOCS; i++) {
        my_free(ptrs[i]);
    }
    
    printf("Passed.\n");
}

int main(void) {
    printf("--- Stress Tests ---\n");
    test_stress_alloc_free();
    printf("All stress tests passed!\n");
    return 0;
}
