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

test: test_basic
	./test_basic

stress: test_stress
	./test_stress

clean:
	rm -f $(OBJS) test_basic test_stress
