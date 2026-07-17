#include "workload_gen.h"
#include <stdio.h>
#include <time.h>
#include <sys/time.h>

void *ptrs[MAX_PTRS] = {NULL};

double get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000.0) + (tv.tv_usec / 1000.0);
}

int main(void) {
    bench_op_t *ops = malloc(sizeof(bench_op_t) * NUM_OPS);
    generate_workload(ops, NUM_OPS);
    
    double start_time = get_time_ms();
    
    for (int i = 0; i < NUM_OPS; i++) {
        bench_op_t op = ops[i];
        if (op.type == OP_MALLOC) {
            ptrs[op.ptr_idx] = malloc(op.size);
        } else if (op.type == OP_FREE) {
            free(ptrs[op.ptr_idx]);
            ptrs[op.ptr_idx] = NULL;
        } else if (op.type == OP_REALLOC) {
            ptrs[op.ptr_idx] = realloc(ptrs[op.ptr_idx], op.size);
        }
    }
    
    double end_time = get_time_ms();
    
    // Cleanup remaining
    for (int i = 0; i < MAX_PTRS; i++) {
        if (ptrs[i]) {
            free(ptrs[i]);
        }
    }
    
    free(ops);
    
    printf("glibc Allocator Time: %.2f ms\n", end_time - start_time);
    return 0;
}
