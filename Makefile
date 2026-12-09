# Uso:
#   make                       compila ./kv
#   make test                  compila y ejecuta los tests
#   make clean                 borra build/ y ./kv
#   make SAN=-fsanitize=thread compila con ThreadSanitizer en vez de ASan

CC = gcc

CFLAGS = -std=c17 -Wall -Wextra -pedantic -g -Iinclude -pthread
SAN ?= -fsanitize=address,undefined

CFLAGS += $(SAN)

SRC = $(wildcard src/*.c)
OBJ = $(patsubst src/%.c,build/%.o,$(SRC))
DEP = $(OBJ:.o=.d)

TEST_SRC = $(filter-out src/main.c,$(SRC))

all: kv

kv: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^

build/%.o: src/%.c
	mkdir -p build
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

build:
	mkdir -p build

test: test/test_main.c $(TEST_SRC) | build
	$(CC) $(CFLAGS) -o build/test_runner test/test_main.c $(TEST_SRC)
	./build/test_runner

clean:
	rm -rf build kv

-include $(DEP)

.PHONY: all test clean
