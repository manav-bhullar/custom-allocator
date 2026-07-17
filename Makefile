CC = clang
CFLAGS = -Wall -Wextra -Wpedantic -Werror -g -Wno-deprecated-declarations -std=c11

SRC_DIR = src
TEST_DIR = tests
BENCH_DIR = bench

SRCS = $(SRC_DIR)/allocator.c
OBJS = $(SRCS:.c=.o)

all: allocator test_basic test_stress

allocator: $(OBJS)
	# Just compiling the object for now since we have no main program in src

test_basic: $(TEST_DIR)/test_basic.c $(OBJS)
	$(CC) $(CFLAGS) $^ -o $@

test_stress: $(TEST_DIR)/test_stress.c $(OBJS)
	$(CC) $(CFLAGS) $^ -o $@

test_bugs: $(TEST_DIR)/test_bugs.c $(SRCS)
	$(CC) $(CFLAGS) -fsanitize=address $^ -o $@

bench_allocator: $(BENCH_DIR)/bench_allocator.c $(OBJS)
	$(CC) $(CFLAGS) -O3 $^ -o $@

bench_glibc: $(BENCH_DIR)/bench_glibc.c
	$(CC) $(CFLAGS) -O3 $^ -o $@

test: test_basic
	./test_basic

stress: test_stress
	./test_stress

bugs: test_bugs
	# We expect these to crash, so we don't run them as part of standard tests
	# Run manually: ./test_bugs df OR ./test_bugs uaf

bench: bench_allocator bench_glibc
	./bench_allocator
	./bench_glibc

clean:
	rm -f $(OBJS) test_basic test_stress test_bugs bench_allocator bench_glibc
