#Compiler and flags
CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -g

#Source files.
SRCS = src/main.c \
       src/scanner.c \
       src/parser.c \
       src/expr_parser.c \
       src/semantic.c \
       src/symtable.c \
       src/codegen.c \
       src/error.c \
       src/utils.c

#Output
TARGET = ifj26_compiler

#Phony targets to avoid conflicts with files of the same name 
.PHONY: all build clean check build-check test

#Default target
all: build

#Compile all source files at once into the final executable
build:
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET)

#Run unit tests for scanner
test:
	$(CC) $(CFLAGS) src/utils.c tests/scanner/test_scanner.c src/scanner.c -o tests/scanner/test_scanner
	./tests/scanner/test_scanner
	rm -f tests/scanner/test_scanner

#Remove the generated executable
clean:
	rm -f $(TARGET) tests/scanner/test_scanner

#Check code formatting and run static analysis
check:
	clang-format --style=Google -Werror --dry-run src/*.[ch] || true
	cppcheck --enable=warning,style --suppress=missingIncludeSystem src/*.c || true

#Run checks first, then build
build-check: check build
