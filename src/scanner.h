/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file scanner.h
 * @brief Header file for the lexical analyzer (scanner)
 *
 * @author Jakub Glezl (xglezlj00)
 */

#ifndef SCANNER_H
#define SCANNER_H

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "token.h"

#define STACK_MAX 128

/**
 * @enum ScannerMode
 * @brief List of internal scanner modes
 */
typedef enum {
    MODE_NORMAL,
    MODE_ISTRING_SINGLE,
    MODE_ISTRING_MULTI,
    MODE_INTERP_ID // Parses a single identifier in interpolated strings
} ScannerMode;

/**
 * @struct Scanner
 * @brief Structure holding the complete state of the scanner
 */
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

    // Stack keeping track of the number of spaces for each nested block
    int indent_stack[STACK_MAX];
    int indent_top;
    
    // Number of TOK_DEDENT tokens waiting to be emitted
    // (when closing multiple nested blocks at once)
    int pending_dedents;
    
    // Flag if the scanner is currently at the start of a logical line
    // (to trigger indentation analysis)
    bool at_line_start;

    // Counter for nested parentheses () to ignore TOK_NEWLINE
    int paren_count;

    // Custom buffer for safe multiple lookahead (ungetc)
    int unget_buf[4];
    int unget_count;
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