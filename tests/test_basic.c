#include "../src/allocator.h"
#include <stdio.h>
#include <assert.h>
#include <stdint.h>
#include <string.h>

void test_basic_malloc_free(void) {
    printf("Running test_basic_malloc_free...\n");
    void *ptr1 = my_malloc(128);
    void *ptr2 = my_malloc(256);
    assert(ptr1 != NULL);
    assert(ptr2 != NULL);
    my_free(ptr1);
    my_free(ptr2);
    printf("Passed.\n");
}

void test_alignment(void) {
    printf("Running test_alignment...\n");
    void *ptr = my_malloc(13);
    assert((uintptr_t)ptr % 16 == 0);
    my_free(ptr);
    printf("Passed.\n");
}

void test_calloc(void) {
    printf("Running test_calloc...\n");
    char *ptr = (char *)my_calloc(10, 5);
    assert(ptr != NULL);
    for (int i = 0; i < 50; i++) {
        assert(ptr[i] == 0);
    }
    my_free(ptr);
    printf("Passed.\n");
}

void test_realloc(void) {
    printf("Running test_realloc...\n");
    char *ptr = (char *)my_malloc(10);
    strcpy(ptr, "hello");
    
    char *ptr2 = (char *)my_realloc(ptr, 20);
    assert(ptr2 != NULL);
    assert(strcmp(ptr2, "hello") == 0);
    
    my_free(ptr2);
    printf("Passed.\n");
}

int main(void) {
    printf("--- Basic Tests ---\n");
    test_basic_malloc_free();
    test_alignment();
    test_calloc();
    test_realloc();
    printf("All basic tests passed!\n");
    return 0;
}
