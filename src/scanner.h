#ifndef SCANNER_H
#define SCANNER_H

#include <stdio.h>
#include <stdlib.h>
#include "token.h"

#define STACK_MAX 128

/**
 * @enum ScannerMode
 * @brief List of internal scanner modes
 */
typedef enum {
    MODE_NORMAL,
    MODE_ISTRING_SINGLE,
    MODE_ISTRING_MULTI
} ScannerMode;

/**
 * @struct Scanner
 * @brief Structure holding the complete state of the scanner
 */
typedef struct {
    FILE *source_file;
    int current_line;
    int current_col;

    // Internal FSM state for handling string interpolation modes
    ScannerMode mode_stack[STACK_MAX];
    int stack_top;

    // Dynamic buffer for temporary storage of lexemes (IDs, strings,...)
    char *buffer;
    int buffer_length;
    int buffer_capacity;
} Scanner;

/**
 * @brief Initializes the scanner context
 * 
 * Sets the file pointer, initializes line/col counters, clears the buffer, 
 * and pushes the initial MODE_NORMAL onto the mode stack
 * 
 * @param scanner Pointer to the Scanner structure to be initialized
 * @param source Opened FILE pointer to the source code
 */
void scanner_init(Scanner *scanner, FILE *source);

/**
 * @brief Fetches the next token from the input stream
 * 
 * The scanner internally reads characters and manages its own mode transitions 
 * (pushing/popping the mode_stack) according to the lexical rules
 * 
 * @param scanner Pointer to the initialized Scanner structure
 * @return Token The next recognized token from the source code
 */
Token get_next_token(Scanner *scanner);

/**
 * @brief Cleans up dynamically allocated resources
 * 
 * Frees the dynamically allocated text buffer inside the scanner 
 * to prevent memory leaks after the parsing process is complete
 * 
 * @param scanner Pointer to the Scanner structure
 */
void scanner_buffer_destroy(Scanner *scanner);

#endif // SCANNER_H