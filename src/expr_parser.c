/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file expr_parser.c
 * @brief Bottom-up precedence syntax analyzer for expressions
 * 
 * @author Markus Sedmák (xsedmam00)
 */

#include "expr_parser.h"
#include "parser.h"
#include "scanner.h"
#include "token.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

/**
 * @brief Precedence table symbols
 */
typedef enum {
    SYM_MUL_DIV,    // * /
    SYM_PLUS_MINUS, // + -
    SYM_REL,        // < <= > >=
    SYM_EQ_NOTEQ,   // == !=
    SYM_NOT,        // !
    SYM_AND,        // &&
    SYM_OR,         // ||
    SYM_LPAREN,     // (
    SYM_RPAREN,     // )
    SYM_VALUE,      // Literals and variables
    SYM_END         // End of expression ($)
} table_symbol_t;


/**
 * @brief 11x11 table for operator priorities
 * 
 * Rows: Top symbol on the stack
 * Columns: Current token from input
 * 
 * '<' : Push (push marker '<' and symbol to stack)
 * '>' : Combine (combine symbols between '<' and top into an expression)
 * '=' : Match (pairs '(' with ')')
 * 'E' : Error
 */
static const char prec_table[11][11] = {
    //           */  +-   REL  ==!=  !   &&   ||    (    )    i    $
    /* * / */ { '>', '>', '>', '>', '<', '>', '>', '<', '>', '<', '>' },
    /* +-  */ { '<', '>', '>', '>', '<', '>', '>', '<', '>', '<', '>' },
    /* REL */ { '<', '<', 'E', '>', '<', '>', '>', '<', '>', '<', '>' },
    /* EQ  */ { '<', '<', '<', 'E', '<', '>', '>', '<', '>', '<', '>' },
    /* !   */ { '>', '>', '>', '>', '<', '>', '>', '<', '>', '<', '>' },
    /* &&  */ { '<', '<', '<', '<', '<', '>', '>', '<', '>', '<', '>' },
    /* ||  */ { '<', '<', '<', '<', '<', '<', '>', '<', '>', '<', '>' },
    /* (   */ { '<', '<', '<', '<', '<', '<', '<', '<', '=', '<', 'E' },
    /* )   */ { '>', '>', '>', '>', 'E', '>', '>', 'E', '>', 'E', '>' },
    /* i   */ { '>', '>', '>', '>', 'E', '>', '>', 'E', '>', 'E', '>' },
    /* $   */ { '<', '<', '<', '<', '<', '<', '<', '<', 'E', '<', 'E' }
};

/**
 * @brief Types of items on the stack
 */
typedef enum {
    STACK_SYMBOL,   // Regular symbol or $
    STACK_EXPR,     // Expression
    STACK_MARKER    // Marker ('<')
} stack_type_t;

/**
 * @brief One item on the stack
 */
typedef struct {
    stack_type_t type;
    table_symbol_t symbol;
    Token token;
} stack_item_t;

/**
 * @brief Stack for expressions
 */
typedef struct {
    stack_item_t *items;
    int top;
    int capacity;
} expr_stack_t;

/**
 * @brief Initializes the stack with size 16
 * 
 * @param stack Pointer to the stack
 */
static void expr_stack_init(expr_stack_t *stack) {
    stack->capacity = 16;
    stack->top = -1;
    stack->items = malloc(stack->capacity * sizeof(stack_item_t));
    if (!stack->items) {
        fprintf(stderr, "Memory allocation failed for expression stack\n");
        exit(99);
    }
}

/**
 * @brief Pushes an item to the stack
 * 
 * @param stack Pointer to the stack
 * @param item Item to push
 */
static void expr_stack_push(expr_stack_t *stack, stack_item_t item) {
    if (stack->top + 1 >= stack->capacity) {
        stack->capacity *= 2;
        stack_item_t *new_items = realloc(stack->items, stack->capacity * sizeof(stack_item_t));
        if (!new_items) {
            fprintf(stderr, "Memory reallocation failed for expression stack\n");
            exit(99);
        }
        stack->items = new_items;
    }

    stack->top++;
    stack->items[stack->top] = item;
}

/**
 * @brief Frees the stack memory
 * 
 * @param stack Pointer to the stack
 */
static void expr_stack_destroy(expr_stack_t *stack) {
    if (stack->items != NULL) {
        free(stack->items);
        stack->items = NULL;
    }
    stack->top = -1;
    stack->capacity = 0;
}

/**
 * @brief Finds the first terminal symbol from the top of the stack
 * 
 * @param stack Pointer to the stack
 * @return Index of the symbol, or -1 if not found
 */
static int expr_stack_top_symbol_index_finder(expr_stack_t *stack) {
    for (int i = stack->top; i >= 0; i--) {
        if (stack->items[i].type == STACK_SYMBOL) {
            return i;
        }
    }
    return -1;
}

/**
 * @brief Inserts marker '<' right after the top terminal symbol
 * 
 * @param stack Pointer to the stack
 */
static void expr_stack_insert_marker(expr_stack_t *stack) {
    if (stack->top + 1 >= stack->capacity) {
        stack->capacity *= 2;
        stack_item_t *new_items = realloc(stack->items, stack->capacity * sizeof(stack_item_t));
        if (!new_items) {
            fprintf(stderr, "Memory reallocation failed\n");
            exit(99);
        }
        stack->items = new_items;
    }

    int index = expr_stack_top_symbol_index_finder(stack); 
    int index_for_marker = index + 1;
    for (int i = stack->top; i >= index_for_marker; i--) {
        stack->items[i + 1] = stack->items[i];
    }
    stack->top++;
    stack->items[index_for_marker].type = STACK_MARKER;
}

/**
 * @brief Converts scanner token type to table symbol
 * 
 * @param type Scanner token type
 * @param symbol Output pointer for table symbol
 * @return true if valid symbol, false otherwise
 */
static bool token_to_symbol(TokenType type, bool expect_operand, table_symbol_t *symbol) {
    switch (type) {
        case TOK_INT_LIT:
        case TOK_DOUBLE_LIT:
        case TOK_STRING_LIT:
        case TOK_UNIT_LIT:
        case TOK_TRUE:
        case TOK_FALSE:
        case TOK_ID:
        case TOK_INTERP_START:
            *symbol = SYM_VALUE;
            return true;
        case TOK_PLUS:
        case TOK_MINUS:
            if(expect_operand){
                *symbol = SYM_NOT;
            } else {
                *symbol = SYM_PLUS_MINUS;
            }
            return true;
        case TOK_STAR:
        case TOK_SLASH:
            *symbol = SYM_MUL_DIV;
            return true;
        case TOK_LT:
        case TOK_LE:
        case TOK_GT:
        case TOK_GE:
            *symbol = SYM_REL;
            return true;
        case TOK_EQ:
        case TOK_NEQ:
            *symbol = SYM_EQ_NOTEQ;
            return true;
        case TOK_NEG:
            *symbol = SYM_NOT;
            return true;
        case TOK_AND:
            *symbol = SYM_AND;
            return true;
        case TOK_OR:
            *symbol = SYM_OR;
            return true;
        case TOK_LPAREN:
            *symbol = SYM_LPAREN;
            return true;
        case TOK_RPAREN:
            *symbol = SYM_RPAREN;
            return true;
        default:
            return false;
    }
}

/**
 * @brief Checks if token means end of expression ($)
 * 
 * @param type Scanner token type
 * @param paren_depth Number of open parentheses
 * @return true if end of expression, false otherwise
 */
static bool is_end_of_expr(TokenType type, int paren_depth) {
    if (paren_depth > 0) {
        return false;
    }

    switch (type) {
        case TOK_NEWLINE:
        case TOK_DEDENT:
        case TOK_EOF:
        case TOK_SEMICOLON:
        case TOK_THEN:
        case TOK_DO:
        case TOK_ELSE:
        case TOK_COMMA:
        case TOK_RPAREN:
        case TOK_RBRACE:
            return true;
        default:
            return false;
    }
}

/**
 * @brief Prints syntax error and exits with code 2
 * 
 * @param msg Error message
 * @param p Pointer to parser
 */
static void expr_error(const char *msg, Parser *p) {
    fprintf(stderr, "Syntax Error (Line %d, Col %d): %s\n",
            p->current_token.line, p->current_token.col, msg);
    exit(2);
}

/**
 * @brief Checks symbols on stack and combines them into an expression
 * 
 * Finds the '<' marker and checks if symbols match:
 * - Value: literal or variable
 * - Not: ! expression
 * - Parentheses: ( expression )
 * - Binary: expression op expression
 * 
 * @param stack Pointer to the stack
 * @param p Pointer to parser
 */
static void verify_and_combine(expr_stack_t *stack, Parser *p) {
    if (stack->top < 0) {
        expr_error("Syntax error: No items to combine", p);
    }

    // Find '<' marker from the top
    int marker_index = -1;
    for (int i = stack->top; i >= 0; i--) {
        if (stack->items[i].type == STACK_MARKER) {
            marker_index = i;
            break;
        }
    }

    if (marker_index == -1) {
        expr_error("Syntax error: No marker found on stack", p);
    }

    if (marker_index + 1 > stack->top) {
        expr_error("Syntax error: No symbols to combine after marker", p);
    }
    
    int count = stack->top - marker_index;

    if (count == 1) {
        // Value: number, string, boolean or variable
        if (stack->items[marker_index + 1].type != STACK_SYMBOL ||
            stack->items[marker_index + 1].symbol != SYM_VALUE) {
            expr_error("Expected value in expression", p);
        }
    } else if (count == 2) {
        // Unit literal: ( )
        bool is_unit = (stack->items[marker_index + 1].type == STACK_SYMBOL &&
                        stack->items[marker_index + 1].symbol == SYM_LPAREN &&
                        stack->items[marker_index + 2].type == STACK_SYMBOL &&
                        stack->items[marker_index + 2].symbol == SYM_RPAREN);

        // Unary operation: ! expression, - expression, + expression
        bool is_unary = (stack->items[marker_index + 1].type == STACK_SYMBOL &&
                         stack->items[marker_index + 1].symbol == SYM_NOT &&
                         stack->items[marker_index + 2].type == STACK_EXPR);

        if (!is_unit && !is_unary) {
            expr_error("Invalid syntax in expression", p);
        }
    } else if (count == 3) {
        // Parentheses: ( expression )
        bool is_paren = (stack->items[marker_index + 1].type == STACK_SYMBOL &&
                         stack->items[marker_index + 1].symbol == SYM_LPAREN &&
                         stack->items[marker_index + 2].type == STACK_EXPR &&
                         stack->items[marker_index + 3].type == STACK_SYMBOL &&
                         stack->items[marker_index + 3].symbol == SYM_RPAREN);

        // Binary: expression op expression
        bool is_binary = (stack->items[marker_index + 1].type == STACK_EXPR &&
                          stack->items[marker_index + 2].type == STACK_SYMBOL &&
                          (stack->items[marker_index + 2].symbol == SYM_PLUS_MINUS ||
                           stack->items[marker_index + 2].symbol == SYM_MUL_DIV ||
                           stack->items[marker_index + 2].symbol == SYM_REL ||
                           stack->items[marker_index + 2].symbol == SYM_EQ_NOTEQ ||
                           stack->items[marker_index + 2].symbol == SYM_AND ||
                           stack->items[marker_index + 2].symbol == SYM_OR) &&
                          stack->items[marker_index + 3].type == STACK_EXPR);

        if (!is_paren && !is_binary) {
            expr_error("Invalid syntax in expression", p);
        }
    } else {
        expr_error("Invalid expression syntax", p);
    }

    // Combine symbols into an expression
    stack->items[marker_index].type = STACK_EXPR;
    stack->top = marker_index;
}

/**
 * @brief Parses the contents of an interpolation block: ${ expr } or ${ block }
 * 
 * Supports single expressions, multiline expressions, and blocks of statements
 * (including variable definitions, control flow, and expressions separated by newlines or semicolons).
 * 
 * @param p Pointer to parser
 */
static void parse_interp_block_or_expr(Parser *p) {
    // If empty right away: ${} -> error
    if (p->current_token.type == TOK_RBRACE) {
        expr_error("Expected expression or block in interpolated string", p);
    }

    // Skip leading newlines
    while (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
    }

    // If empty after newlines: ${\n} -> error
    if (p->current_token.type == TOK_RBRACE || p->current_token.type == TOK_EOF) {
        expr_error("Expected expression or block in interpolated string", p);
    }

    bool has_indent = false;
    if (p->current_token.type == TOK_INDENT) {
        has_indent = true;
        next_token(p);
    }

    // Skip any newlines after indent
    while (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
    }

    int stmt_count = 0;
    while (p->current_token.type != TOK_RBRACE &&
           p->current_token.type != TOK_DEDENT &&
           p->current_token.type != TOK_EOF) {
        TokenType before_type = p->current_token.type;
        check_statement(p);
        if (before_type != TOK_NEWLINE && before_type != TOK_SEMICOLON) {
            stmt_count++;
        }
    }

    if (stmt_count == 0) {
        expr_error("Expected expression or statement in interpolated string", p);
    }

    if (has_indent) {
        check_token(p, TOK_DEDENT, "Expected dedent after indented block in interpolated string");
    }

    // Skip trailing newlines before closing '}'
    while (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
    }
}

/**
 * @brief Main function for parsing expressions
 * 
 * Uses precedence table to parse tokens until only the expression remains.
 * Handles function calls by calling recursive parser.
 * 
 * @param p Pointer to parser
 * @return 0 on success (exits with code 2 on error)
 */
int parse_expr(Parser *p) {
    expr_stack_t stack;
    expr_stack_init(&stack);

    // Put $ at the bottom of the stack
    stack_item_t end_marker = { .type = STACK_SYMBOL, .symbol = SYM_END, .token = p->current_token };
    expr_stack_push(&stack, end_marker);

    int paren_depth = 0;
    bool expect_operand = true;

    while (true) {
        // Find top terminal symbol on stack
        int top_index = expr_stack_top_symbol_index_finder(&stack);
        if (top_index == -1) {
            expr_stack_destroy(&stack);
            expr_error("No terminal symbol found on stack", p);
        }
        table_symbol_t top_symbol = stack.items[top_index].symbol;

        // Get table symbol for current token
        table_symbol_t current_symbol;
        if (is_end_of_expr(p->current_token.type, paren_depth)) {
            current_symbol = SYM_END;
        } else {
            bool is_valid = token_to_symbol(p->current_token.type, expect_operand, &current_symbol);
            if (!is_valid) {
                expr_stack_destroy(&stack);
                expr_error("Unexpected token in expression", p);
            }
        }

        // If both are $, check if stack has the completed expression
        if (top_symbol == SYM_END && current_symbol == SYM_END) {
            if (stack.top == 1 && stack.items[1].type == STACK_EXPR) {
                break;
            } else {
                expr_stack_destroy(&stack);
                expr_error("Syntax error: Incomplete expression", p);
            }
        }

        char action = prec_table[top_symbol][current_symbol];

        if (action == '<') {
            // Push: add '<' marker, push symbol, read next token
            expr_stack_insert_marker(&stack);

            stack_item_t item = {
                .type = STACK_SYMBOL,
                .symbol = current_symbol,
                .token = p->current_token
            };
            expr_stack_push(&stack, item);

            if (current_symbol == SYM_LPAREN) {
                paren_depth++;
            }

            next_token(p);

            if (current_symbol == SYM_VALUE || current_symbol == SYM_RPAREN) {
                expect_operand = false;
            } else {
                expect_operand = true;
            }
            
            // Interpolated string: parse internal fragments and closing quote
            if (item.token.type == TOK_INTERP_START) {
                while (p->current_token.type != TOK_INTERP_END && p->current_token.type != TOK_EOF) {
                    if (p->current_token.type == TOK_INTERP_RAW) {
                        next_token(p);
                    } else if (p->current_token.type == TOK_DOLLAR) {
                        next_token(p);
                        check_token(p, TOK_ID, "Expected identifier after '$' in interpolated string");
                    } else if (p->current_token.type == TOK_LBRACE) {
                        next_token(p);
                        parse_interp_block_or_expr(p);
                        check_token(p, TOK_RBRACE, "Expected '}' after expression in interpolated string");
                    } else {
                        expr_error("Unexpected token in interpolated string", p);
                    }
                }
                check_token(p, TOK_INTERP_END, "Expected end of interpolated string");
                expect_operand = false;
                if (p->current_token.type == TOK_DOT) {
                    check_call_or_tail(p);
                    stack.items[stack.top - 1].type = STACK_EXPR;
                    stack.top--;
                }
            } else if (item.token.type == TOK_ID && (p->current_token.type == TOK_LPAREN || p->current_token.type == TOK_DOT)) {
                // Function call: parse arguments and replace with an expression
                check_call_or_tail(p);
                stack.items[stack.top - 1].type = STACK_EXPR;
                stack.top--;
            }
        } else if (action == '=') {
            expect_operand = false;
            // Match: push ')' and read next token
            stack_item_t item = {
                .type = STACK_SYMBOL,
                .symbol = current_symbol,
                .token = p->current_token
            };
            expr_stack_push(&stack, item);

            paren_depth--;
            next_token(p);
        } else if (action == '>') {
            // Combine symbols into an expression
            verify_and_combine(&stack, p);
        } else {
            expr_stack_destroy(&stack);
            expr_error("Syntax error in expression", p);
        }
    }

    expr_stack_destroy(&stack);
    return 0;
}