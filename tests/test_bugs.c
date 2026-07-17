#include "../src/allocator.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void trigger_double_free(void) {
    printf("Triggering double-free...\n");
    void *ptr = my_malloc(128);
    my_free(ptr);
    my_free(ptr); // Double free!
}

void trigger_use_after_free(void) {
    printf("Triggering use-after-free...\n");
    char *ptr = (char *)my_malloc(128);
    my_free(ptr);
    // Access memory past the free_meta_t struct (16 bytes)
    // to reliably hit the ASan poisoned region
    ptr[32] = 'X'; 
    printf("Wrote to freed memory!\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("Usage: %s [df|uaf]\n", argv[0]);
        return 1;
    }
    
    if (strcmp(argv[1], "df") == 0) {
        trigger_double_free();
    } else if (strcmp(argv[1], "uaf") == 0) {
        trigger_use_after_free();
    } else {
        printf("Unknown bug type: %s\n", argv[1]);
        return 1;
    }
    return 0;
}
