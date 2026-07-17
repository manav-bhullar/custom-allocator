# Custom Memory Allocator

A production-quality memory allocator written in C, built as a systems engineering portfolio project. This project implements `malloc`, `free`, `calloc`, and `realloc` using a modern architecture designed for performance, robustness, and thread safety.

## Features & Architecture

* **Segregated Free Lists:** Uses power-of-2 size classes for O(1) best-fit allocations. Free blocks are maintained in 10 separate bins based on their sizes.
* **Immediate Coalescing:** Performs bidirectional O(1) coalescing upon `free` to aggressively combat memory fragmentation.
* **In-Place Reallocation:** `realloc` checks if the adjacent next block is free and large enough, allowing in-place expansion without copying memory.
* **Thread Safety:** 
  * Features dual locking strategies toggleable via macros. 
  * Includes a coarse-grained global mutex (`API_LOCK`) for default usage.
  * Supports a fine-grained locking strategy (`USE_FINE_LOCKS`) that uses per-bin mutexes for concurrency, while using a layout lock strictly for coalescing and splitting to remain deadlock-free.
* **Alignment Guarantee:** All returned memory blocks are aligned to 16 bytes, complying with modern system ABI requirements.
* **Metadata Integrity Protection (Canaries):** Implements a magic header canary (`0xDEADC0DEBEEFCAFE`) to detect heap overflow and metadata corruption early.
* **AddressSanitizer Integration:** Explicitly poisons freed memory regions using ASan macros. This catches `use-after-free` and `double-free` logic errors accurately during development.

## Building and Testing

```bash
# Compile library and run basic validation tests
make test

# Run stress tests
make stress

# Run benchmark against glibc's malloc
make bench

# Run intentional bug triggers (requires AddressSanitizer)
make bugs
./test_bugs df    # Triggers Double-Free
./test_bugs uaf   # Triggers Use-After-Free
./test_bugs canary # Triggers Metadata Corruption
```

## Benchmarks

The benchmark suite (`make bench`) generates a deterministic pseudo-random workload containing 100,000 operations (60% malloc, 30% free, 10% realloc) across 10,000 active pointers.

**Performance comparison (macOS arm64):**
- **glibc Allocator:** 6.15 ms
- **Custom Allocator:** 6.59 ms

Our allocator is highly competitive with standard library implementations in single-threaded microbenchmarks, thanks to segregated free list lookups and inline coalescing.

## Engineering Trade-offs

1. **Internal fragmentation vs Speed:** Using power-of-2 segregated bins increases internal fragmentation slightly compared to a purely sorted `best-fit` list, but reduces search time from O(N) to O(1).
2. **Metadata Overhead:** Each block has a 48-byte metadata header (including next/prev pointers and the canary). While high for small allocations, the `prev` pointer allows for O(1) backward coalescing, avoiding O(N) heap scans on every `free`.
3. **Eager Coalescing vs Deferred:** This allocator coalesces immediately on `free`. Eager coalescing reduces fragmentation but increases the cost of individual `free` calls. A deferred/lazy coalescing strategy could be faster under specific high-thrashing workloads.
4. **Lock Granularity:** Fine-grained locking reduces contention but introduces locking overhead for simple operations. The design uses a global layout lock during coalescing which is safe from deadlocks but can bottleneck if multiple threads free blocks simultaneously.

## Implementation Deep Dive

The memory blocks utilize an explicit segregated free list system. When a block is active, the payload immediately follows the `block_meta_t` header. When freed, a `free_meta_t` struct overlays the payload space, chaining the free blocks into a doubly-linked list inside the appropriate size-class bin. This prevents the need for additional external memory to manage free pointers.
