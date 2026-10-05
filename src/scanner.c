#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include "scanner.h"

// Initial size of the dynamic buffer for storing lexemes
#define INITIAL_BUFFER_CAPACITY 32

//Internal helper functions

/**
 * @brief Macro that prints a formatted error message to stderr and exits
 * 
 * Uses C99 variadic macros (__VA_ARGS__) to pass any number of arguments directly 
 */
#define die(...) \
    do { \
        fprintf(stderr, "Fatal Error: "); \
        fprintf(stderr, __VA_ARGS__); \
        fprintf(stderr, "\n"); \
        exit(EXIT_FAILURE); \
    } while(0)

/**
 * @brief Allocates memory safely, aborts the program if allocation fails
 * 
 */
static void *xmalloc(size_t size) {
    void *ptr = malloc(size);
    if (!ptr && size > 0) {
        die("Memory allocation failed (xmalloc for %zu bytes).", size);
    }
    return ptr;
}

/**
 * @brief Reallocates memory safely, aborts the program if reallocation fails
 */
static void *xrealloc(void *ptr, size_t size) {
    void *new_ptr = realloc(ptr, size);
    if (!new_ptr && size > 0) {
        die("Memory reallocation failed (xrealloc for %zu bytes).", size);
    }
    return new_ptr;
}

/**
 * @brief Macro to safely free memory and set the dangling pointer to NULL
 */
#define xfree(ptr) do { \
    if ((ptr) != NULL) { \
        free(ptr); \
        (ptr) = NULL; \
    } \
} while(0)

/**
 * @brief (Static) Pushes a new mode onto the scanner's mode stack
 * 
 * @param scanner Pointer to the Scanner structure
 * @param mode The mode to push
 * @return true if successful, false if the stack is full (stack overflow)
 */
static bool push_mode(Scanner *scanner, ScannerMode mode) {
    if (scanner->stack_top >= STACK_MAX - 1) {
        // Stack overflow - nesting is too deep
        fprintf(stderr, "Lexical Error: Mode stack overflow (nesting too deep).\n");
        return false;
    }
    scanner->mode_stack[++(scanner->stack_top)] = mode;
    return true;
}

/**
 * @brief (Static) Pops the currently active mode from the mode stack
 * 
 * @param scanner Pointer to the Scanner structure
 * @return true if successful, false if trying to pop the last remaining mode
 */
static bool pop_mode(Scanner *scanner) {
    if (scanner->stack_top <= 0) {
        // Stack underflow - lexical error, cannot pop the root MODE_NORMAL
        fprintf(stderr, "Lexical Error: Mode stack underflow (unmatched closure).\n");
        return false;
    }
    scanner->stack_top--;
    return true;
}

/**
 * @brief (Static) Returns the currently active mode without popping it
 * 
 * @param scanner Pointer to the Scanner structure
 * @return ScannerMode The active mode at the top of the stack
 */
static ScannerMode current_mode(Scanner *scanner) {
    /* stack_top is always >= 0 because:
    1. scanner_init() immediately pushes the base MODE_NORMAL, setting stack_top to 0
    2. pop_mode() condition that rejects popping if stack_top <= 0
    */
    return scanner->mode_stack[scanner->stack_top];
}

/**
 * @brief (Static) Appends a character to the scanner's dynamic buffer
 */
static void append_to_buffer(Scanner *scanner, char c) {
    // Check if more space is needed (including +1 for the null terminator)
    if (scanner->buffer_length + 1 >= scanner->buffer_capacity) {
        scanner->buffer_capacity *= 2;
        // xrealloc to automatically handle memory exhaustion by calling die()
        scanner->buffer = (char *)xrealloc(scanner->buffer, scanner->buffer_capacity);
    }
    scanner->buffer[scanner->buffer_length++] = c;
    // Ensure string is always null-terminated
    scanner->buffer[scanner->buffer_length] = '\0';
}

/**
 * @brief (Static) Clears the scanner's buffer for the next token
 */
static void clear_buffer(Scanner *scanner) {
    scanner->buffer_length = 0;
    if (scanner->buffer_capacity > 0) {
        scanner->buffer[0] = '\0';
    }
}

void scanner_init(Scanner *scanner, FILE *source) {
    if (!scanner) return;

    scanner->source_file = source;
    scanner->current_line = 1;
    scanner->current_col = 1;

    // Initialize mode stack
    scanner->stack_top = -1;
    // Base state is always NORMAL
    push_mode(scanner, MODE_NORMAL);

    // Initialize dynamic buffer
    scanner->buffer_capacity = INITIAL_BUFFER_CAPACITY;
    scanner->buffer_length = 0;
    scanner->buffer = (char *)xmalloc(scanner->buffer_capacity);
    scanner->buffer[0] = '\0';
}

void scanner_buffer_destroy(Scanner *scanner) {
    if (!scanner) return;
    
    // Safely free the buffer memory and avoid dangling pointers
    xfree(scanner->buffer);
    
    scanner->buffer_capacity = 0;
    scanner->buffer_length = 0;
}