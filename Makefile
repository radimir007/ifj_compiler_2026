#Compiler and flags
CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -g

CFLAGSTEST = -Wall -Wextra -std=c11 -g -D_POSIX_C_SOURCE=200809L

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
.PHONY: all build clean check build-check test test_semantic
.PHONY: all build clean check build-check test test-scanner test-parser

#Default target
all: build

#Compile all source files at once into the final executable
build:
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET)

#Run all unit tests
test: test-scanner test-parser

#Run unit tests for scanner
test-scanner:
	$(CC) $(CFLAGS) src/utils.c tests/scanner/test_scanner.c src/scanner.c -o tests/scanner/test_scanner
	./tests/scanner/test_scanner
	rm -f tests/scanner/test_scanner

#Run unit and integration tests for semantic analyzer
test_semantic:
	$(CC) $(CFLAGSTEST) -Isrc tests/semantic/test_semantic.c src/semantic.c src/parser.c src/expr_parser.c src/scanner.c src/symtable.c src/ast.c src/utils.c src/error.c -o tests/semantic/test_semantic
	./tests/semantic/test_semantic
	rm -f tests/semantic/test_semantic

#Remove the generated executable and test binaries
#Run unit tests for parser
test-parser:
	$(CC) $(CFLAGS) src/utils.c src/ast.c tests/parser/test_parser.c src/parser.c src/scanner.c src/expr_parser.c src/error.c -o tests/parser/test_parser
	./tests/parser/test_parser
	rm -f tests/parser/test_parser

#Remove the generated executable
clean:
	rm -f $(TARGET) tests/scanner/test_scanner tests/semantic/test_semantic
	rm -f $(TARGET) tests/scanner/test_scanner tests/parser/test_parser

#Check code formatting and run static analysis
check:
	clang-format --style=Google -Werror --dry-run src/*.[ch] || true
	cppcheck --enable=warning,style --suppress=missingIncludeSystem src/*.c || true

#Run checks first, then build
build-check: check build