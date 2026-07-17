CC = clang
CFLAGS = -Wall -Wextra -Wpedantic -Werror -g -Wno-deprecated-declarations -std=c11

SRC_DIR = src
TEST_DIR = tests
BENCH_DIR = bench

SRCS = $(SRC_DIR)/allocator.c
OBJS = $(SRCS:.c=.o)

all: allocator

allocator: $(OBJS)
	# Just compiling the object for now since we have no main program in src

clean:
	rm -f $(OBJS)
