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
 * @brief Macro for internal compiler errors (exits with code 99)
 */
#define die_internal(...) \
    do { \
        fprintf(stderr, "Internal Error: "); \
        fprintf(stderr, __VA_ARGS__); \
        fprintf(stderr, "\n"); \
        exit(99); \
    } while(0)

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
 * @brief Allocates memory safely, aborts the program if allocation fails
 * 
 */
static void *xmalloc(size_t size) {
    void *ptr = malloc(size);
    if (!ptr && size > 0) {
        die_internal("Memory allocation failed (xmalloc for %zu bytes).", size);
    }
    return ptr;
}

/**
 * @brief Reallocates memory safely, aborts the program if reallocation fails
 */
static void *xrealloc(void *ptr, size_t size) {
    void *new_ptr = realloc(ptr, size);
    if (!new_ptr && size > 0) {
        die_internal("Memory reallocation failed (xrealloc for %zu bytes).", size);
    }
    return new_ptr;
}

/**
 * @brief Checks if a given string is a keyword
 * 
 * Compares the accumulated string in the buffer with all keywords
 * 
 * @param str The string to check
 * @return TokenType The specific keyword token, or TOK_ID if it's a regular identifier
 */
static TokenType check_keyword(const char *str) {
    // Standard keywords
    if (strcmp(str, "def") == 0) return TOK_DEF;
    if (strcmp(str, "do") == 0) return TOK_DO;
    if (strcmp(str, "Double") == 0) return TOK_DOUBLE;
    if (strcmp(str, "else") == 0) return TOK_ELSE;
    if (strcmp(str, "if") == 0) return TOK_IF;
    if (strcmp(str, "import") == 0) return TOK_IMPORT;
    if (strcmp(str, "Int") == 0) return TOK_INT;
    if (strcmp(str, "return") == 0) return TOK_RETURN;
    if (strcmp(str, "String") == 0) return TOK_STRING;
    if (strcmp(str, "then") == 0) return TOK_THEN;
    if (strcmp(str, "Unit") == 0) return TOK_UNIT;
    if (strcmp(str, "val") == 0) return TOK_VAL;
    if (strcmp(str, "var") == 0) return TOK_VAR;
    if (strcmp(str, "while") == 0) return TOK_WHILE;
    
    // Extension keywords
    if (strcmp(str, "true") == 0) return TOK_TRUE;
    if (strcmp(str, "false") == 0) return TOK_FALSE;
    if (strcmp(str, "Boolean") == 0) return TOK_BOOLEAN;
    if (strcmp(str, "extension") == 0) return TOK_EXTENSION;

    return TOK_ID;
}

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
        die_internal("Mode stack overflow (nesting too deep).");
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
        // Stack underflow - error, cannot pop the root MODE_NORMAL
        fprintf(stderr, "Internal Error: Mode stack underflow (unmatched closure).\n");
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

/**
 * @brief (Static) Pushes a new indentation level (number of spaces) onto the stack
 * 
 * @param scanner Pointer to the Scanner structure
 * @param spaces Number of spaces in the indentation
 * @return true if successful, false if stack is full
 */
static bool push_indent(Scanner *scanner, int spaces) {
    if (scanner->indent_top >= STACK_MAX - 1) {
        die_internal("Indentation stack overflow (nesting too deep).");
    }
    scanner->indent_stack[++(scanner->indent_top)] = spaces;
    return true;
}

/**
 * @brief (Static) Pops an indentation level from the stack
 * 
 * @param scanner Pointer to the Scanner structure
 * @return true if successful, false if trying to pop the base level (0 spaces)
 */
static bool pop_indent(Scanner *scanner) {
    if (scanner->indent_top <= 0) {
        // Base indentation level (0 spaces) cannot be popped
        return false;
    }
    scanner->indent_top--;
    return true;
}

/**
 * @brief (Static) Returns the current active indentation level (spaces)
 * 
 * @param scanner Pointer to the Scanner structure
 * @return int Number of spaces at the current indentation level
 */
static int current_indent(Scanner *scanner) {
    return scanner->indent_stack[scanner->indent_top];
}

void scanner_init(Scanner *scanner, FILE *source) {
    if (!scanner) return;

    scanner->source_file = source;
    scanner->current_line = 1;
    scanner->current_col = 1;

    // Initialize mode stack (for string interpolation)
    scanner->stack_top = -1;
    push_mode(scanner, MODE_NORMAL);

    // Initialize indentation tracking
    scanner->indent_top = -1;
    // Base level indentation is 0 spaces
    push_indent(scanner, 0);
    scanner->pending_dedents = 0;
    // The first line starts immediately
    scanner->at_line_start = true;
    scanner->paren_count = 0;
    // Initialize custom unget buffer
    scanner->unget_count = 0;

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

/**
 * @brief (Static) Reads the next character from the input and updates positions
 * 
 * @param scanner Pointer to the Scanner structure
 * @return int The read character or EOF
 */
static int next_char(Scanner *scanner) {
    int c;
    
    // If there are characters in unget buffer, read from there first
    if (scanner->unget_count > 0) {
        c = scanner->unget_buf[--(scanner->unget_count)];
    } else {
        c = fgetc(scanner->source_file);
    }
    
    if (c != EOF) {
        if (c == '\n') {
            scanner->current_line++;
            scanner->current_col = 1;
        } else {
            scanner->current_col++;
        }
    }
    return c;
}

/**
 * @brief (Static) Puts a character back into the input stream and updates positions
 * 
 * @param scanner Pointer to the Scanner structure
 * @param c The character to return to the stream
 */
static void unget_char(Scanner *scanner, int c) {
    if (c != EOF) {
        // Use unget buffer
        if (scanner->unget_count < 4) {
            scanner->unget_buf[scanner->unget_count++] = c;
        } else {
            die_internal("Unget buffer overflow.");
        }
        
        // Move the reading head one step back for accurate error reporting
        if (c == '\n') {
            scanner->current_line--;
        } else {
            scanner->current_col--;
        }
    }
}

/**
 * @brief (Static) Skips nested block comment and checks trailing chars after newline
 */
static void skip_block_comment(Scanner *scanner, bool *contained_newline, bool *hit_eof) {
    int nesting_level = 1;
    *contained_newline = false;
    *hit_eof = false;

    while (nesting_level > 0) {
        int c = next_char(scanner);
        if (c == EOF) {
            die("Lexical Error 1 (Line %d): Unterminated block comment.", scanner->current_line);
        }
        if (c == '\n') {
            *contained_newline = true;
        }
        if (c == '/') {
            int check_c = next_char(scanner);
            if (check_c == '*') nesting_level++;
            else unget_char(scanner, check_c);
        } else if (c == '*') {
            int check_c = next_char(scanner);
            if (check_c == '/') nesting_level--;
            else unget_char(scanner, check_c);
        }
    }

    if (*contained_newline) {
        int check_trailing;
        while ((check_trailing = next_char(scanner)) != '\n' && check_trailing != EOF) {
            if (check_trailing != ' ' && check_trailing != '\t' && check_trailing != '\r') {
                die("Lexical Error 1 (Line %d): Unexpected characters after a block comment containing a newline.", scanner->current_line);
            }
        }
        if (check_trailing == EOF) {
            *hit_eof = true;
        }
    }
}

/**
 * @brief Fetches the next token from the input stream
 * 
 * Handles indentation tracking (TOK_INDENT/TOK_DEDENT), 
 * mode switching (normal/interpolated strings) 
 * and parses individual lexemes
 * 
 * @param scanner Pointer to the initialized Scanner structure
 * @return Token The next recognized token from the source code
 */
Token get_next_token(Scanner *scanner) {
    Token token;
    token.type = TOK_EOF;
    token.attribute.string_val = NULL;
    token.line = scanner->current_line;
    token.col = scanner->current_col;
    
    // Process any pending DEDENT tokens from previous line analyses
    if (scanner->pending_dedents > 0) {
        scanner->pending_dedents--;
        token.type = TOK_DEDENT;
        token.line = scanner->current_line;
        token.col = scanner->current_col;
        return token;
    }

    // Handle line indentation
    if (scanner->at_line_start) {
        int space_count = 0;
        bool saw_tab = false;
        bool saw_block_comment = false;
        int c;

        // Count leading spaces
        while ((c = next_char(scanner)) == ' ') {
            space_count++;
        }
        while (c == ' ' || c == '\t' || c == '\r') {
            if (c == '\t') saw_tab = true;
            c = next_char(scanner);
        }

        // Ignore comments at line start so they do not affect indentation
        while (c == '/') {
            int next_c = next_char(scanner);
            if (next_c == '/') {
                if (saw_tab) {
                    die("Lexical Error 1 (Line %d): Tabulator used for indentation.", scanner->current_line);
                }
                while ((c = next_char(scanner)) != '\n' && c != EOF) {
                }
                break;
            } else if (next_c == '*') {
                if (saw_tab) {
                    die("Lexical Error 1 (Line %d): Tabulator used for indentation.", scanner->current_line);
                }
                saw_block_comment = true;
                bool contained_newline = false;
                bool hit_eof = false;
                skip_block_comment(scanner, &contained_newline, &hit_eof);
                if (contained_newline) {
                    if (hit_eof) {
                        c = EOF;
                        break;
                    }
                    scanner->at_line_start = true;
                    if (scanner->paren_count == 0) {
                        token.type = TOK_NEWLINE;
                        token.line = scanner->current_line;
                        token.col = scanner->current_col;
                        return token;
                    }
                    return get_next_token(scanner);
                }
                c = next_char(scanner);
                while (c == ' ' || c == '\t' || c == '\r') {
                    c = next_char(scanner);
                }
                continue;
            }
            unget_char(scanner, next_c);
            break;
        }

        // Ignore indentation if the line contains only whitespace/comments or EOF
        if (c == '\n' || c == EOF) {
            if (c == EOF) {
                // If there are active indentation levels, 
                // emit missing DEDENTs before EOF
                if (scanner->indent_top > 0) {
                    scanner->pending_dedents = scanner->indent_top - 1;
                    // Reset to the base indentation level (0 spaces)
                    scanner->indent_top = 0;
                    scanner->indent_stack[0] = 0;
                    token.type = TOK_DEDENT;
                    token.line = scanner->current_line;
                    token.col = scanner->current_col;
                    return token;
                }
                token.type = TOK_EOF;
                return token;
            }
            // Remain at the start of the next line
            scanner->at_line_start = true;
            if (saw_block_comment && scanner->paren_count == 0) {
                token.type = TOK_NEWLINE;
                token.line = scanner->current_line;
                token.col = scanner->current_col;
                return token;
            }
            return get_next_token(scanner);
        }

        // Tabulator at the start of a non-empty line - Lexical Error 1
        if (saw_tab) {
            die("Lexical Error 1 (Line %d): Tabulator used for indentation.", scanner->current_line);
        }

        // Valid character found (put it back for the main FSM)
        unget_char(scanner, c);
        scanner->at_line_start = false;

        int current_level = current_indent(scanner);

        // Blocks are not created inside parentheses
        if (scanner->paren_count > 0) {
            // Lines inside parentheses must be indented more than the logical line
            if (space_count <= current_level) {
                die("Lexical Error 1 (Line %d): Lines inside parentheses must be indented more than the logical line.", scanner->current_line);
            }
            // Do not emit INDENT/DEDENT tokens, proceed to the main FSM
        } 
        else {
            // Entering a deeper block
            if (space_count > current_level) {
                push_indent(scanner, space_count);
                token.type = TOK_INDENT;
                token.line = scanner->current_line;
                token.col = scanner->current_col;
                return token;
            } 
            // Exiting one or more blocks
            else if (space_count < current_level) {
                int dedents_to_emit = 0;
                
                while (scanner->indent_top > 0 && space_count < current_indent(scanner)) {
                    pop_indent(scanner);
                    dedents_to_emit++;
                }

                if (space_count != current_indent(scanner)) {
                    die("Lexical Error 1 (Line %d): Inconsistent indentation level.", scanner->current_line);
                }

                if (dedents_to_emit > 0) {
                    token.type = TOK_DEDENT;
                    token.line = scanner->current_line;
                    token.col = scanner->current_col;
                    scanner->pending_dedents = dedents_to_emit - 1;
                    return token;
                }
            }
        }
    }

    // Main Finite State Machine (FSM)
    clear_buffer(scanner);
    int c;

    while (1) {
        // Record position before reading the next character
        // Ensures whitespace doesn't shift the starting position of the token
        token.line = scanner->current_line;
        token.col = scanner->current_col;
        c = next_char(scanner);
        
        switch (current_mode(scanner)) {
            
            case MODE_NORMAL:
                // Initial state for MODE_NORMAL
                if (c == EOF) {
                    // Emit missing DEDENTs even if EOF is reached mid-line
                    if (scanner->indent_top > 0) {
                        scanner->pending_dedents = scanner->indent_top - 1;
                        scanner->indent_top = 0;
                        scanner->indent_stack[0] = 0;
                        token.type = TOK_DEDENT;
                        return token;
                    }
                    token.type = TOK_EOF;
                    return token;
                }
                
                // newline scanner reset to check indentation on the next line
                if (c == '\n') {
                    scanner->at_line_start = true;
                    if (scanner->paren_count > 0) {
                        // Re-enter get_next_token so the next line's indentation is checked
                        return get_next_token(scanner);
                    }
                    token.type = TOK_NEWLINE;
                    return token;
                }
                
                // Ignore whitespaces between tokens
                if (c == ' ' || c == '\t' || c == '\r') {
                    continue; 
                }

                // Comments and vivision Operator
                if (c == '/') {
                    int next_c = next_char(scanner);
                    
                    if (next_c == '/') {
                        // Line comment, skip everything until \n or EOF
                        while ((c = next_char(scanner)) != '\n' && c != EOF) {
                            // Ignore characters inside the comment
                        }
                        // Put \n or EOF back so the main loop can process it 
                        // as a newline token (line comments act as a newline)
                        unget_char(scanner, c); 
                        continue;
                    } 
                    else if (next_c == '*') {
                        bool contained_newline = false;
                        bool hit_eof = false;
                        skip_block_comment(scanner, &contained_newline, &hit_eof);
                        
                        // If the block comment contained a newline, it acts as a TOK_NEWLINE
                        if (contained_newline) {
                            scanner->at_line_start = true;
                            if (scanner->paren_count > 0) {
                                return get_next_token(scanner);
                            }
                            token.type = TOK_NEWLINE;
                            return token;
                        }
                        continue;
                    } 
                    else {
                        // division operator
                        unget_char(scanner, next_c);
                        token.type = TOK_SLASH;
                        return token;
                    }
                }


                // Compound and relational operators
                if (c == '=') {
                    int next_c = next_char(scanner);
                    if (next_c == '=') {
                        token.type = TOK_EQ;
                        return token;
                    } else if (next_c == '>') {
                        // LAMBDAS extension
                        token.type = TOK_ARROW;
                        return token;
                    } else {
                        unget_char(scanner, next_c);
                        token.type = TOK_ASSIGN;
                        return token;
                    }
                }
                
                if (c == '!') {
                    int next_c = next_char(scanner);
                    if (next_c == '=') {
                        token.type = TOK_NEQ;
                        return token;
                    } else {
                        unget_char(scanner, next_c);
                        // BOOLTHEN extension
                        token.type = TOK_NEG;
                        return token;
                    }
                }
                
                if (c == '<') {
                    int next_c = next_char(scanner);
                    if (next_c == '=') {
                        token.type = TOK_LE;
                        return token;
                    } else {
                        unget_char(scanner, next_c);
                        token.type = TOK_LT;
                        return token;
                    }
                }
                
                if (c == '>') {
                    int next_c = next_char(scanner);
                    if (next_c == '=') {
                        token.type = TOK_GE;
                        return token;
                    } else {
                        unget_char(scanner, next_c);
                        token.type = TOK_GT;
                        return token;
                    }
                }

                if (c == '&') {
                    int next_c = next_char(scanner);
                    if (next_c == '&') {
                        // BOOLTHEN extension
                        token.type = TOK_AND;
                        return token;
                    } else {
                        unget_char(scanner, next_c);
                        die("Lexical Error 1 (Line %d): Unexpected character '&'. Expected '&&'.", scanner->current_line);
                    }
                }

                if (c == '|') {
                    int next_c = next_char(scanner);
                    if (next_c == '|') {
                        // BOOLTHEN extension
                        token.type = TOK_OR;
                        return token;
                    } else {
                        unget_char(scanner, next_c);
                        die("Lexical Error 1 (Line %d): Unexpected character '|'. Expected '||'.", scanner->current_line);
                    }
                }

                // Single-character Operators and syntax
                switch (c) {
                    case '+': token.type = TOK_PLUS; return token;
                    case '-': token.type = TOK_MINUS; return token;
                    case '*': token.type = TOK_STAR; return token;
                    case '(': 
                        scanner->paren_count++; 
                        token.type = TOK_LPAREN; 
                        return token;
                    case ')': 
                        if (scanner->paren_count > 0) scanner->paren_count--; 
                        token.type = TOK_RPAREN; 
                        return token;
                    case '{': token.type = TOK_LBRACE; return token;
                    case '}': 
                    // If the scanner was pushed to NORMAL due to an interpolated expression "${...}", 
                    // closing the brace pops the NORMAL mode, returning to the string mode
                    // The base NORMAL mode cannot be popped
                    if (scanner->stack_top > 0) {
                     pop_mode(scanner);
                    }
                    token.type = TOK_RBRACE; 
                    return token;
                    case ',': token.type = TOK_COMMA; return token;
                    case ':': token.type = TOK_COLON; return token;
                    case ';': token.type = TOK_SEMICOLON; return token;
                    case '.': token.type = TOK_DOT; return token;
                    case '@': token.type = TOK_AT; return token;
                }

                // Identifiers, keywords, and interpolated string starts
                // Identifiers start with a letter or underscore
                if (isalpha(c) || c == '_') {
                    
                    // Interpolated strings
                    if (c == 's') {
                        int next_c = next_char(scanner);
                        if (next_c == '"') {
                            int q2 = next_char(scanner);
                            if (q2 == '"') {
                                int q3 = next_char(scanner);
                                if (q3 == '"') {
                                    // Start of multi-line interpolated string
                                    push_mode(scanner, MODE_ISTRING_MULTI);
                                    token.type = TOK_INTERP_START;
                                    return token;
                                }
                                unget_char(scanner, q3);
                            }
                            unget_char(scanner, q2);
                            
                            // Start of single-line interpolated string
                            push_mode(scanner, MODE_ISTRING_SINGLE);
                            token.type = TOK_INTERP_START;
                            return token;
                        }
                        // Not an interpolated string, put the char back and treat 's' as identifier
                        unget_char(scanner, next_c);
                    }

                    // Standard identifier accumulation
                    append_to_buffer(scanner, c);
                    while (1) {
                        c = next_char(scanner);
                        if (isalnum(c) || c == '_') {
                            append_to_buffer(scanner, c);
                        } else {
                            unget_char(scanner, c);
                            break;
                        }
                    }

                    // Underscore alone is not a valid identifier
                    if (strcmp(scanner->buffer, "_") == 0) {
                        die("Lexical Error 1 (Line %d): Underscore alone is not a valid identifier.", scanner->current_line);
                    }
                    
                    token.type = check_keyword(scanner->buffer);
                    if (token.type == TOK_ID) {
                        token.attribute.string_val = (char *)xmalloc(scanner->buffer_length + 1);
                        strcpy(token.attribute.string_val, scanner->buffer);
                    }
                    return token;
                }

                // Numeric literals (int/double)
                // number starts with a digit or dot followed by a digit
                bool is_number = false;
                if (isdigit(c)) {
                    is_number = true;
                } else if (c == '.') {
                    int check_c = next_char(scanner);
                    if (isdigit(check_c)) {
                        is_number = true;
                    }
                    unget_char(scanner, check_c);
                }

                if (is_number) {
                    bool is_double = false;
                    
                    // Parse the integer part (if it doesn't start with dot)
                    if (c == '.') {
                        is_double = true;
                        append_to_buffer(scanner, c);
                    } else {
                        if (c == '0') {
                            append_to_buffer(scanner, c);
                            int next_c = next_char(scanner);
                            if (isdigit(next_c)) {
                                die("Lexical Error 1 (Line %d): Non-zero literal cannot start with zero.", scanner->current_line);
                            }
                            unget_char(scanner, next_c);
                        } else {
                            append_to_buffer(scanner, c);
                            bool last_was_underscore = false;
                            while (1) {
                                int next_c = next_char(scanner);
                                if (isdigit(next_c)) {
                                    append_to_buffer(scanner, next_c);
                                    last_was_underscore = false;
                                } else if (next_c == '_') {
                                    if (last_was_underscore) die("Lexical Error 1 (Line %d): Multiple consecutive underscores.", scanner->current_line);
                                    append_to_buffer(scanner, next_c);
                                    last_was_underscore = true;
                                } else {
                                    if (last_was_underscore) die("Lexical Error 1 (Line %d): Number part cannot end with underscore.", scanner->current_line);
                                    unget_char(scanner, next_c);
                                    break;
                                }
                            }
                        }
                    }
                    
                    // Parse fractional part
                    if (!is_double) {
                        int next_c = next_char(scanner);
                        if (next_c == '.') {
                            int next_next_c = next_char(scanner);
                            if (isdigit(next_next_c)) {
                                is_double = true;
                                // Append '.'
                                append_to_buffer(scanner, next_c);
                                // Append first fractional digit
                                append_to_buffer(scanner, next_next_c);
                                
                                bool last_was_underscore = false;
                                while (1) {
                                    int frac_c = next_char(scanner);
                                    if (isdigit(frac_c)) {
                                        append_to_buffer(scanner, frac_c);
                                        last_was_underscore = false;
                                    } else if (frac_c == '_') {
                                        if (last_was_underscore) die("Lexical Error 1 (Line %d): Multiple underscores in fraction.", scanner->current_line);
                                        append_to_buffer(scanner, frac_c);
                                        last_was_underscore = true;
                                    } else {
                                        if (last_was_underscore) die("Lexical Error 1 (Line %d): Fractional part ends with underscore.", scanner->current_line);
                                        unget_char(scanner, frac_c);
                                        break;
                                    }
                                }
                            } else {
                                // Integer followed by dot operator
                                unget_char(scanner, next_next_c);
                                unget_char(scanner, next_c);
                            }
                        } else {
                            unget_char(scanner, next_c);
                        }
                    } else if (is_double && c == '.') {
                        // Starts with dot, parse the remaining fractional digits
                        bool last_was_underscore = false;
                        while (1) {
                            int frac_c = next_char(scanner);
                            if (isdigit(frac_c)) {
                                append_to_buffer(scanner, frac_c);
                                last_was_underscore = false;
                            } else if (frac_c == '_') {
                                if (last_was_underscore) die("Lexical Error 1 (Line %d): Multiple underscores in fraction.", scanner->current_line);
                                append_to_buffer(scanner, frac_c);
                                last_was_underscore = true;
                            } else {
                                if (last_was_underscore) die("Lexical Error 1 (Line %d): Fractional part ends with underscore.", scanner->current_line);
                                unget_char(scanner, frac_c);
                                break;
                            }
                        }
                    }
                    
                    // Parse exponent part
                    int next_c = next_char(scanner);
                    if (next_c == 'e' || next_c == 'E') {
                        is_double = true;
                        append_to_buffer(scanner, next_c);
                        
                        int sign_c = next_char(scanner);
                        if (sign_c == '+' || sign_c == '-') {
                            append_to_buffer(scanner, sign_c);
                        } else {
                            unget_char(scanner, sign_c);
                        }
                        
                        bool has_digit = false;
                        bool last_was_underscore = false;
                        while (1) {
                            int exp_c = next_char(scanner);
                            if (isdigit(exp_c)) {
                                append_to_buffer(scanner, exp_c);
                                has_digit = true;
                                last_was_underscore = false;
                            } else if (exp_c == '_') {
                                if (!has_digit || last_was_underscore) die("Lexical Error 1 (Line %d): Invalid underscore in exponent.", scanner->current_line);
                                append_to_buffer(scanner, exp_c);
                                last_was_underscore = true;
                            } else {
                                if (last_was_underscore) die("Lexical Error 1 (Line %d): Exponent ends with underscore.", scanner->current_line);
                                unget_char(scanner, exp_c);
                                break;
                            }
                        }
                        if (!has_digit) {
                            die("Lexical Error 1 (Line %d): Exponent must have at least one digit.", scanner->current_line);
                        }
                    } else {
                        unget_char(scanner, next_c);
                    }
                    
                    // Suffix check
                    next_c = next_char(scanner);
                    if (next_c == 'd' || next_c == 'D') {
                        is_double = true;
                        int after_suffix = next_char(scanner);
                        if (isalnum(after_suffix) || after_suffix == '_') {
                            die("Lexical Error 1 (Line %d): Invalid suffix for numeric literal.", scanner->current_line);
                        }
                        unget_char(scanner, after_suffix);
                    } else if (next_c == 'f' || next_c == 'F') {
                        die("Lexical Error 1 (Line %d): Suffix f/F is not supported.", scanner->current_line);
                    } else if (isalpha(next_c) || next_c == '_') {
                        die("Lexical Error 1 (Line %d): Invalid suffix for numeric literal.", scanner->current_line);
                    } else {
                        unget_char(scanner, next_c);
                    }
                    
                    // Cleanup buffer (remove underscores)
                    char *clean_str = (char *)xmalloc(scanner->buffer_length + 1);
                    int j = 0;
                    for (int i = 0; i < scanner->buffer_length; i++) {
                        if (scanner->buffer[i] != '_') {
                            clean_str[j++] = scanner->buffer[i];
                        }
                    }
                    clean_str[j] = '\0';
                    
                    if (is_double) {
                        token.type = TOK_DOUBLE_LIT;
                        token.attribute.double_val = strtod(clean_str, NULL);
                    } else {
                        token.type = TOK_INT_LIT;
                        token.attribute.int_val = strtoll(clean_str, NULL, 10);
                    }
                    
                    xfree(clean_str);
                    return token;
                }

                // Regular strings (single-line and multi-line)
                if (c == '"') {
                    int next_c = next_char(scanner);
                    if (next_c == '"') {
                        int next_next_c = next_char(scanner);
                        if (next_next_c == '"') {
                            // Multi-line string """
                            while (1) {
                                int str_c = next_char(scanner);
                                if (str_c == EOF) {
                                    die("Lexical Error 1 (Line %d): Unterminated multi-line string.", scanner->current_line);
                                }
                                
                                // Lookahead for closing """
                                if (str_c == '"') {
                                    int q2 = next_char(scanner);
                                    if (q2 == '"') {
                                        int q3 = next_char(scanner);
                                        if (q3 == '"') {
                                            // Successfully found closing """
                                            break;
                                        }
                                        unget_char(scanner, q3);
                                    }
                                    unget_char(scanner, q2);
                                }
                                // Multi-line string does NOT process escapes
                                append_to_buffer(scanner, str_c);
                            }
                            token.type = TOK_STRING_LIT;
                            token.attribute.string_val = (char *)xmalloc(scanner->buffer_length + 1);
                            strcpy(token.attribute.string_val, scanner->buffer);
                            return token;
                        } else {
                            unget_char(scanner, next_next_c);
                            // if empty string ""
                            token.type = TOK_STRING_LIT;
                            token.attribute.string_val = (char *)xmalloc(1);
                            token.attribute.string_val[0] = '\0';
                            return token;
                        }
                    } else {
                        unget_char(scanner, next_c);
                        
                        // Single-line string "
                        while (1) {
                            int str_c = next_char(scanner);
                            // Unescaped newline is an error in single-line strings
                            if (str_c == EOF || str_c == '\n') {
                                die("Lexical Error 1 (Line %d): Unterminated string or unescaped newline.", scanner->current_line);
                            }
                            if (str_c == '"') {
                                break;
                            }
                            
                            // Process escape sequences
                            if (str_c == '\\') {
                                int esc_c = next_char(scanner);
                                switch (esc_c) {
                                    case 'n': append_to_buffer(scanner, '\n'); break;
                                    case 't': append_to_buffer(scanner, '\t'); break;
                                    case 'r': append_to_buffer(scanner, '\r'); break;
                                    case '"': append_to_buffer(scanner, '"'); break;
                                    case '\\': append_to_buffer(scanner, '\\'); break;
                                    default: die("Lexical Error 1 (Line %d): Invalid escape sequence '\\%c'.", scanner->current_line, esc_c);
                                }
                            } else {
                                append_to_buffer(scanner, str_c);
                            }
                        }
                        token.type = TOK_STRING_LIT;
                        token.attribute.string_val = (char *)xmalloc(scanner->buffer_length + 1);
                        strcpy(token.attribute.string_val, scanner->buffer);
                        return token;
                    }
                }

                break;

            case MODE_ISTRING_SINGLE:
                // If there is nothing in the buffer yet, check what the first character is
                if (scanner->buffer_length == 0) {
                    if (c == EOF || c == '\n') {
                        die("Lexical Error 1 (Line %d): Unterminated interpolated string or unescaped newline.", scanner->current_line);
                    }
                    if (c == '"') {
                        // End of the interpolated string
                        pop_mode(scanner);
                        token.type = TOK_INTERP_END;
                        return token;
                    }
                    if (c == '$') {
                        int next_c = next_char(scanner);
                        if (next_c == '$') {
                            // Escaped dollar sign "$$" translates to a single "$" in the string
                            append_to_buffer(scanner, '$');
                        } else if (next_c == '{') {
                            // Start of an expression block "${"
                            push_mode(scanner, MODE_NORMAL);
                            token.type = TOK_LBRACE;
                            return token;
                        } else if (isalpha(next_c) || next_c == '_') {
                            // Start of a variable interpolation "$id"
                            // return the dollar sign as a special start token 
                            // and switch to NORMAL to the identifier next
                            unget_char(scanner, next_c);
                            push_mode(scanner, MODE_INTERP_ID);
                            token.type = TOK_DOLLAR;
                            return token;
                        } else {
                            die("Lexical Error 1 (Line %d): Invalid usage of '$' in interpolated string.", scanner->current_line);
                        }
                    } else if (c == '\\') {
                        // Process escape sequences for single-line strings
                        int esc_c = next_char(scanner);
                        switch (esc_c) {
                            case 'n': append_to_buffer(scanner, '\n'); break;
                            case 't': append_to_buffer(scanner, '\t'); break;
                            case 'r': append_to_buffer(scanner, '\r'); break;
                            case '"': append_to_buffer(scanner, '"'); break;
                            case '\\': append_to_buffer(scanner, '\\'); break;
                            default: die("Lexical Error 1 (Line %d): Invalid escape sequence '\\%c'.", scanner->current_line, esc_c);
                        }
                    } else {
                        // Regular character
                        append_to_buffer(scanner, c);
                    }
                } 
                
                // reading characters until something 
                // breaks the raw string part ('"', '$', '\n', EOF)
                while (1) {
                    c = next_char(scanner);
                    
                    if (c == EOF || c == '\n') {
                        die("Lexical Error 1 (Line %d): Unterminated interpolated string or unescaped newline.", scanner->current_line);
                    }
                    
                    if (c == '"' || c == '$') {
                        // hit a boundary, put the character back for the 
                        // next call to process it
                        unget_char(scanner, c);
                        break; 
                    }
                    
                    if (c == '\\') {
                        int esc_c = next_char(scanner);
                        switch (esc_c) {
                            case 'n': append_to_buffer(scanner, '\n'); break;
                            case 't': append_to_buffer(scanner, '\t'); break;
                            case 'r': append_to_buffer(scanner, '\r'); break;
                            case '"': append_to_buffer(scanner, '"'); break;
                            case '\\': append_to_buffer(scanner, '\\'); break;
                            default: die("Lexical Error 1 (Line %d): Invalid escape sequence '\\%c'.", scanner->current_line, esc_c);
                        }
                    } else {
                        append_to_buffer(scanner, c);
                    }
                }
                
                // Return the accumulated string segment as a raw interpolated string part
                token.type = TOK_INTERP_RAW;
                token.attribute.string_val = (char *)xmalloc(scanner->buffer_length + 1);
                strcpy(token.attribute.string_val, scanner->buffer);
                return token;

            case MODE_ISTRING_MULTI:
                if (scanner->buffer_length == 0) {
                    if (c == EOF) {
                        die("Lexical Error 1 (Line %d): Unterminated multi-line interpolated string.", scanner->current_line);
                    }
                    if (c == '"') {
                        int q2 = next_char(scanner);
                        if (q2 == '"') {
                            int q3 = next_char(scanner);
                            if (q3 == '"') {
                                // End of the multi-line interpolated string
                                pop_mode(scanner);
                                token.type = TOK_INTERP_END;
                                return token;
                            }
                            unget_char(scanner, q3);
                        }
                        unget_char(scanner, q2);
                        // If it is not """, it's just a regular quote inside the string
                        append_to_buffer(scanner, '"');
                    } else if (c == '$') {
                        int next_c = next_char(scanner);
                        if (next_c == '$') {
                            append_to_buffer(scanner, '$');
                        } else if (next_c == '{') {
                            push_mode(scanner, MODE_NORMAL);
                            token.type = TOK_LBRACE;
                            return token;
                        } else if (isalpha(next_c) || next_c == '_') {
                            unget_char(scanner, next_c);
                            push_mode(scanner, MODE_INTERP_ID);
                            token.type = TOK_DOLLAR;
                            return token;
                        } else {
                            die("Lexical Error 1 (Line %d): Invalid usage of '$' in interpolated string.", scanner->current_line);
                        }
                    } else {
                        // Multi-line strings do not process escape sequences
                        append_to_buffer(scanner, c);
                    }
                }
                
                while (1) {
                    c = next_char(scanner);
                    
                    if (c == EOF) {
                        die("Lexical Error 1 (Line %d): Unterminated multi-line interpolated string.", scanner->current_line);
                    }
                    
                    if (c == '$') {
                        unget_char(scanner, c);
                        break;
                    }
                    
                    if (c == '"') {
                        int q2 = next_char(scanner);
                        if (q2 == '"') {
                            int q3 = next_char(scanner);
                            if (q3 == '"') {
                                // We hit the closing """
                                unget_char(scanner, q3);
                                unget_char(scanner, q2);
                                unget_char(scanner, c);
                                break;
                            }
                            unget_char(scanner, q3);
                        }
                        unget_char(scanner, q2);
                        // Just a regular quote
                        append_to_buffer(scanner, c);
                    } else {
                        append_to_buffer(scanner, c);
                    }
                }
                
                token.type = TOK_INTERP_RAW;
                token.attribute.string_val = (char *)xmalloc(scanner->buffer_length + 1);
                strcpy(token.attribute.string_val, scanner->buffer);
                return token;

            case MODE_INTERP_ID:
                if (isalpha(c) || c == '_') {
                    append_to_buffer(scanner, c);
                    while (1) {
                        c = next_char(scanner);
                        if (isalnum(c) || c == '_') {
                            append_to_buffer(scanner, c);
                        } else {
                            unget_char(scanner, c);
                            break;
                        }
                    }

                    // Underscore alone is not a valid identifier in interpolation
                    if (strcmp(scanner->buffer, "_") == 0) {
                        die("Lexical Error 1 (Line %d): Underscore alone is not a valid identifier.", scanner->current_line);
                    }

                    // Immediately return to the previous interpolated string mode
                    pop_mode(scanner);
                    token.type = check_keyword(scanner->buffer);
                    if (token.type == TOK_ID) {
                        token.attribute.string_val = (char *)xmalloc(scanner->buffer_length + 1);
                        strcpy(token.attribute.string_val, scanner->buffer);
                    }
                    return token;
                }

                die("Lexical Error 1 (Line %d): Expected identifier after '$'.", scanner->current_line);
        }
        
        // If a character falls through without returning a token, it's an error
        die("Lexical Error 1 (Line %d): Unexpected character '%c'.", scanner->current_line, c);
    }

    return token;
}
