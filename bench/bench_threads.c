#include "workload_gen.h"
#include "../src/allocator.h"
#include <stdio.h>
#include <pthread.h>
#include <time.h>
#include <stdlib.h>

#define NUM_THREADS 8
#define OPS_PER_THREAD (NUM_OPS / NUM_THREADS)

void *ptrs[NUM_THREADS][MAX_PTRS] = {{NULL}};
bench_op_t *thread_ops[NUM_THREADS];

double get_time_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ts.tv_sec * 1000.0) + (ts.tv_nsec / 1000000.0);
}

void* thread_func(void* arg) {
    int t_id = *(int*)arg;
    bench_op_t *ops = thread_ops[t_id];
    
    for (int i = 0; i < OPS_PER_THREAD; i++) {
        bench_op_t op = ops[i];
        if (op.type == OP_MALLOC) {
            ptrs[t_id][op.ptr_idx] = my_malloc(op.size);
        } else if (op.type == OP_FREE) {
            my_free(ptrs[t_id][op.ptr_idx]);
            ptrs[t_id][op.ptr_idx] = NULL;
        } else if (op.type == OP_REALLOC) {
            ptrs[t_id][op.ptr_idx] = my_realloc(ptrs[t_id][op.ptr_idx], op.size);
        }
    }
    return NULL;
}

int main(void) {
    pthread_t threads[NUM_THREADS];
    int thread_ids[NUM_THREADS];

    // Generate workload for each thread
    for (int i = 0; i < NUM_THREADS; i++) {
        thread_ops[i] = malloc(sizeof(bench_op_t) * OPS_PER_THREAD);
        generate_workload(thread_ops[i], OPS_PER_THREAD);
        thread_ids[i] = i;
    }

    double start_time = get_time_ms();
    
    for (int i = 0; i < NUM_THREADS; i++) {
        pthread_create(&threads[i], NULL, thread_func, &thread_ids[i]);
    }
    
    for (int i = 0; i < NUM_THREADS; i++) {
        pthread_join(threads[i], NULL);
    }
    
    double end_time = get_time_ms();
    
    // Cleanup
    for (int t = 0; t < NUM_THREADS; t++) {
        for (int i = 0; i < MAX_PTRS; i++) {
            if (ptrs[t][i]) {
                my_free(ptrs[t][i]);
            }
        }
        free(thread_ops[t]);
    }
    
    printf("Time: %.2f ms\n", end_time - start_time);
    return 0;
}
