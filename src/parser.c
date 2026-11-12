/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file parser.c
 * @brief Recursive descent syntax analyzer (LL parser)
 * 
 * @author Markus Sedmák (xsedmam00)
 */

#include "parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "expr_parser.h"

/**
 * @brief Prints syntax error and exits with code 2
 * 
 * @param msg Error description
 * @param p Pointer to parser
 */
static void parsing_error(const char* msg, Parser* p) {
    fprintf(stderr, "Syntax Error (Line %d, Col %d): %s\n",
            p->current_token.line, p->current_token.col, msg);
    exit(2);
}

/**
 * @brief Peeks at the n-th token ahead (1-based index)
 * 
 * @param p Pointer to parser
 * @param n Lookahead depth (1 = next token, 2 = token after next, etc.)
 * @return Token Lookahead token
 */
Token peek_token_nth(Parser* p, int n) {
    while (p->lookahead_count < n && p->lookahead_count < LOOKAHEAD_MAX) {
        p->lookahead_buf[p->lookahead_count] = get_next_token(p->scanner);
        p->lookahead_count++;
    }
    return p->lookahead_buf[n - 1];
}

/**
 * @brief Peeks at the next token without advancing the current token
 * 
 * @param p Pointer to parser
 * @return Token Lookahead token
 */
Token peek_token(Parser* p) {
    return peek_token_nth(p, 1);
}

/**
 * @brief Frees token string and gets next token from scanner or lookahead buffer
 * 
 * @param p Pointer to parser
 */
void next_token(Parser* p) {
    if (p->current_token.type == TOK_ID ||
        p->current_token.type == TOK_STRING_LIT ||
        p->current_token.type == TOK_INTERP_RAW) {
        free(p->current_token.attribute.string_val);
        p->current_token.attribute.string_val = NULL;
    }
    if (p->lookahead_count > 0) {
        p->current_token = p->lookahead_buf[0];
        for (int i = 0; i < p->lookahead_count - 1; i++) {
            p->lookahead_buf[i] = p->lookahead_buf[i + 1];
        }
        p->lookahead_count--;
        p->lookahead_buf[p->lookahead_count].attribute.string_val = NULL;
    } else {
        p->current_token = get_next_token(p->scanner);
    }
}

/**
 * @brief Checks if current token matches expected type and loads next
 * 
 * @param p Pointer to parser
 * @param expected Expected token type
 * @param err_msg Error message to show if check fails
 */
void check_token(Parser* p, TokenType expected, const char* err_msg) {
    if (p->current_token.type == expected) {
        next_token(p);
    } else {
        parsing_error(err_msg, p);
    }
}

/**
 * @brief Checks program start: import ifj26.*
 * 
 * @param p Pointer to parser
 */
static void check_prologue(Parser* p) {
    while (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
    }

    check_token(p, TOK_IMPORT, "Expected 'import' at the beginning of the program");

    if (p->current_token.type == TOK_ID && strcmp(p->current_token.attribute.string_val, "ifj26") == 0) {
        next_token(p);
    } else {
        parsing_error("Expected 'ifj26' after 'import'", p);
    }

    check_token(p, TOK_DOT, "Expected '.' after 'ifj26'");
    check_token(p, TOK_STAR, "Expected '*' after '.' in prologue");
    check_token(p, TOK_NEWLINE, "Expected newline after prologue");
}

/**
 * @brief Rules 58 to 63: Parses data types (Int, Double, String, Unit, Boolean, or function)
 * 
 * @param p Pointer to parser
 */
static void check_type(Parser *p) {
    // Basic types (Rules 58 to 62)
    if (p->current_token.type == TOK_INT ||
        p->current_token.type == TOK_DOUBLE ||
        p->current_token.type == TOK_STRING ||
        p->current_token.type == TOK_UNIT ||
        p->current_token.type == TOK_BOOLEAN) {
        next_token(p);
        return;
    }

    // Rule 63: Function type for LAMBDAS: (T1, T2) => R
    if (p->current_token.type == TOK_LPAREN) {
        next_token(p);

        if (p->current_token.type != TOK_RPAREN) {
            check_type(p);
            while (p->current_token.type == TOK_COMMA) {
                next_token(p);
                check_type(p);
            }
        }
        
        check_token(p, TOK_RPAREN, "Expected ')' in function type");
        check_token(p, TOK_ARROW, "Expected '=>' in function type");
        check_type(p);
        return;
    }

    parsing_error("Expected valid data type (Int, Double, String, Unit, Boolean, or function type)", p);
}

/**
 * @brief Rule 51: Parses parameter: id : type
 * 
 * @param p Pointer to parser
 */
static void check_param(Parser *p) {
    check_token(p, TOK_ID, "Expected parameter name");
    check_token(p, TOK_COLON, "Expected ':' after parameter name");
    check_type(p);
}

/**
 * @brief Rules 49, 50, 52, 53: Parses parameters: (param, param, ...)
 * 
 * @param p Pointer to parser
 */
static void check_param_list(Parser *p) {
    // Rule 50: Empty parameter list: ()
    if (p->current_token.type == TOK_RPAREN) {
        return;
    }

    // Rule 49: First parameter
    check_param(p);

    // Rules 52 and 53: Next parameters separated by comma
    while (p->current_token.type == TOK_COMMA) {
        int comma_line = p->current_token.line;
        next_token(p);
        
        // Allow trailing comma before ')' only if followed by a newline
        if (p->current_token.type == TOK_RPAREN) {
            if (p->current_token.line <= comma_line) {
                parsing_error("Trailing comma must be followed by a newline before ')'", p);
            }
            break;
        }

        check_param(p);
    }
}

/**
 * @brief Rules 10 and 11: Parses parameter lists for functions
 * 
 * @param p Pointer to parser
 */
static void check_func_params(Parser *p) {
    while (p->current_token.type == TOK_LPAREN) {
        next_token(p);
        check_param_list(p);
        check_token(p, TOK_RPAREN, "Expected ')' after parameters");
    }
}

/**
 * @brief Rules 47 and 48: Skips newline if present
 * 
 * @param p Pointer to parser
 */
static void check_newline_or_skip(Parser *p) {
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
    }
}

/**
 * @brief Rules 45 and 46: Parses optional return type (: type)
 * 
 * @param p Pointer to parser
 */
static void check_return_type(Parser *p) {
    if (p->current_token.type == TOK_COLON) {
        next_token(p);
        check_type(p);
    }
}

static void check_lambda_expr(Parser *p);

/**
 * @brief Checks if lookahead indicates a lambda expression starting with '('
 * 
 * @param p Pointer to parser
 * @return true if lambda, false otherwise
 */
static bool is_lambda_ahead(Parser *p) {
    if (p->current_token.type != TOK_LPAREN) {
        return false;
    }
    Token t1 = peek_token_nth(p, 1);
    if (t1.type == TOK_RPAREN) {
        Token t2 = peek_token_nth(p, 2);
        return (t2.type == TOK_ARROW);
    }
    if (t1.type == TOK_ID) {
        Token t2 = peek_token_nth(p, 2);
        return (t2.type == TOK_COLON);
    }
    return false;
}

/**
 * @brief Calls expression parser or lambda parser
 * 
 * @param p Pointer to parser
 */
void check_expr(Parser *p) {
    if (is_lambda_ahead(p)) {
        check_lambda_expr(p);
    } else {
        parse_expr(p);
    }
}

static void check_block(Parser *p);
static void check_else_part(Parser *p);

/**
 * @brief Rule 17: Parses variable definition (val or var)
 * 
 * @param p Pointer to parser
 */
static void check_var_def(Parser *p) {
    next_token(p);
    check_token(p, TOK_ID, "Expected variable name after 'val' or 'var'");
    check_return_type(p);
    check_token(p, TOK_ASSIGN, "Expected '=' in variable definition");
    check_expr(p);
}

/**
 * @brief Rules 26 and 27: Parses else-if or else block
 * 
 * @param p Pointer to parser
 */
static void check_else_continue(Parser *p) {
    if (p->current_token.type == TOK_IF) {
        next_token(p);
        check_expr(p);
        check_token(p, TOK_THEN, "Expected 'then' after 'if' condition in else-if"); 
        check_token(p, TOK_NEWLINE, "Expected newline after 'then' in else-if");
        check_block(p);
        check_else_part(p);
    } else {
        check_token(p, TOK_NEWLINE, "Expected newline after 'else'");
        check_block(p);
    }
}

/**
 * @brief Rules 24 and 25: Parses optional else branch
 * 
 * @param p Pointer to parser
 */
static void check_else_part(Parser *p) {
    if (p->current_token.type == TOK_ELSE) {
        next_token(p);
        check_else_continue(p);
    }
}

/**
 * @brief Rule 18: Parses if-then-else statement
 * 
 * @param p Pointer to parser
 */
static void check_if_stat(Parser *p) {
    next_token(p);
    check_expr(p);
    check_token(p, TOK_THEN, "Expected 'then' after 'if' condition");
    check_token(p, TOK_NEWLINE, "Expected newline after 'then'");
    check_block(p);
    check_else_part(p);
}

/**
 * @brief Rule 19: Parses while loop
 * 
 * @param p Pointer to parser
 */
static void check_while_stat(Parser *p) {
    check_token(p, TOK_WHILE, "Expected 'while' for while loop");
    check_expr(p);
    check_token(p, TOK_DO, "Expected 'do' after 'while' condition");
    check_token(p, TOK_NEWLINE, "Expected newline after 'do'");
    check_block(p);
}

/**
 * @brief Rule 23: Parses optional return expression
 * 
 * @param p Pointer to parser
 */
static void check_opt_expr(Parser *p) {
    if (p->current_token.type != TOK_NEWLINE && p->current_token.type != TOK_DEDENT && p->current_token.type != TOK_SEMICOLON && p->current_token.type != TOK_EOF) {
        check_expr(p);
    }
}

/**
 * @brief Rules 56 and 57: Parses next argument after comma
 * 
 * @param p Pointer to parser
 */
static void check_arg_next(Parser *p) {
    if (p->current_token.type == TOK_COMMA) {
        int comma_line = p->current_token.line;
        next_token(p);
        // Allow trailing comma before ')' only if followed by a newline
        if (p->current_token.type == TOK_RPAREN) {
            if (p->current_token.line <= comma_line) {
                parsing_error("Trailing comma must be followed by a newline before ')'", p);
            }
            return;
        }
        check_expr(p);
        check_arg_next(p);
    }
    // Rule 57: Epsilon (no comma, end of arguments)
}

/**
 * @brief Rules 54 and 55: Parses argument list
 * 
 * @param p Pointer to parser
 */
static void check_arg_list(Parser *p) {
    // Rule 55: Empty argument list: ()
    if (p->current_token.type == TOK_RPAREN) {
        return;
    }

    // Rule 54: First argument followed by next arguments
    check_expr(p);
    check_arg_next(p);
}

/**
 * @brief Parses function call arguments or dot calls: (args) or .id
 * 
 * @param p Pointer to parser
 */
void check_call_or_tail(Parser *p) {
    if (p->current_token.type == TOK_LPAREN) {
        next_token(p);
        check_arg_list(p);
        check_token(p, TOK_RPAREN, "Expected ')' after function call arguments");
        check_call_or_tail(p);
    } else if (p->current_token.type == TOK_DOT) {
        next_token(p);
        check_token(p, TOK_ID, "Expected identifier after '.'");
        check_call_or_tail(p);
    }
}

/**
 * @brief Rules 17 to 23: Parses a single statement in a block
 * 
 * @param p Pointer to parser
 */
void check_statement(Parser *p) {
    // Rule 21: Empty newline inside a block
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
        return;
    }

    // Semicolon statement separator
    if (p->current_token.type == TOK_SEMICOLON) {
        next_token(p);
        return;
    }

    // Rule 17: Variable definition (val or var)
    if (p->current_token.type == TOK_VAL || p->current_token.type == TOK_VAR) {
        check_var_def(p);
        return;
    }

    // Rule 23: Return statement
    if (p->current_token.type == TOK_RETURN) {
        next_token(p);
        check_opt_expr(p);
        return;
    }

    // Rule 19: While loop
    if (p->current_token.type == TOK_WHILE) {
        check_while_stat(p);
        return;
    }

    // Rule 18: If-then-else branch
    if (p->current_token.type == TOK_IF) {
        check_if_stat(p);
        return;
    }

    // Rule 22: Assignment or standalone expression starting with an identifier
    if (p->current_token.type == TOK_ID) {
        Token next = peek_token(p);
        if (next.type == TOK_ASSIGN) {
            next_token(p);
            check_token(p, TOK_ASSIGN, "Expected '=' in assignment");
            check_expr(p);
        } else {
            check_expr(p);
        }
        return;
    }

    // Rule 20: Standalone expression as a statement (literal, parentheses, unary op, or interpolated string)
    if (p->current_token.type == TOK_INT_LIT ||
        p->current_token.type == TOK_DOUBLE_LIT ||
        p->current_token.type == TOK_STRING_LIT ||
        p->current_token.type == TOK_TRUE ||
        p->current_token.type == TOK_FALSE ||
        p->current_token.type == TOK_UNIT_LIT ||
        p->current_token.type == TOK_LPAREN ||
        p->current_token.type == TOK_NEG ||
        p->current_token.type == TOK_MINUS ||
        p->current_token.type == TOK_PLUS ||
        p->current_token.type == TOK_INTERP_START) {
        check_expr(p);
        return;
    }

    parsing_error("Unexpected token in statement", p);
}

/**
 * @brief Parses statements in a block until dedent or EOF
 * 
 * @param p Pointer to parser
 */
static void check_stat_list(Parser *p) {
    while (p->current_token.type != TOK_DEDENT && p->current_token.type != TOK_EOF) {
        check_statement(p);
    }
}

/**
 * @brief Parses indented block: INDENT statements DEDENT
 * 
 * @param p Pointer to parser
 */
static void check_block(Parser *p) {
    check_token(p, TOK_INDENT, "Expected indented block after function header");
    check_statement(p);
    check_stat_list(p);
    check_token(p, TOK_DEDENT, "Expected dedent after block");
}

/**
 * @brief Rules 12 and 13: Parses function body (block or expression)
 * 
 * @param p Pointer to parser
 */
static void check_func_body(Parser *p) {
    if (p->current_token.type == TOK_INDENT) {
        check_block(p);
    } else {
        check_expr(p);
    }
}

/**
 * @brief Rule 9: Parses function definition
 * 
 * @param p Pointer to parser
 */
static void check_func_def(Parser *p) {
    check_token(p, TOK_DEF, "Expected 'def'");
    check_token(p, TOK_ID, "Expected function name after 'def'");
    check_func_params(p);
    check_return_type(p);
    check_token(p, TOK_ASSIGN, "Expected '=' after function header");
    check_newline_or_skip(p);
    check_func_body(p);
}

/**
 * @brief Rules 42 to 44: Parses functions inside extension block
 * 
 * @param p Pointer to parser
 */
static void check_ext_func_list(Parser *p) {
    // Rule 44: End of indented block
    if (p->current_token.type == TOK_DEDENT || p->current_token.type == TOK_EOF) {
        return;
    }
    // Rule 43: Skip empty lines inside extension block
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
        check_ext_func_list(p);
        return;
    }
    // Rule 42: Function definition followed by next functions
    check_func_def(p);
    check_ext_func_list(p);
}

/**
 * @brief Rules 39 and 40: Parses extension body
 * 
 * @param p Pointer to parser
 */
static void check_ext_body(Parser *p) {
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
        check_token(p, TOK_INDENT, "Expected indent before extension function definition");
        check_ext_func_list(p);
        check_token(p, TOK_DEDENT, "Expected dedent after extension function list");
    } else {
        check_func_def(p);
    }
}

/**
 * @brief Rules 37 and 38: Parses extension definition: extension (id: type) ext_body
 * 
 * @param p Pointer to parser
 */
static void check_extension_def(Parser *p) {
    check_token(p, TOK_EXTENSION, "Expected 'extension'");
    check_token(p, TOK_LPAREN, "Expected '(' after 'extension'");
    check_token(p, TOK_ID, "Expected type name after '(' in extension");
    check_token(p, TOK_COLON, "Expected ':' after type name in extension");
    check_type(p);
    check_token(p, TOK_RPAREN, "Expected ')' after type name in extension");
    check_ext_body(p);
}

/**
 * @brief Rules 5 to 8: Parses top-level item (@main, def, extension, newline)
 * 
 * @param p Pointer to parser
 */
static void check_top_item(Parser *p) {
    // Rule 8: Empty line
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
        return;
    }

    // Rule 5: Entry point function marked with @main
    if (p->current_token.type == TOK_AT) {
        next_token(p);
        if (p->current_token.type == TOK_ID && strcmp(p->current_token.attribute.string_val, "main") == 0) {
            next_token(p);
        } else {
            parsing_error("Expected 'main' after '@'", p);
        }
        
        check_newline_or_skip(p);
        check_func_def(p);
        return;
    }

    // Rule 6: Regular function definition starting with 'def'
    if (p->current_token.type == TOK_DEF) {
        check_func_def(p);
        return;
    }

    // Rule 7: Extension definition starting with 'extension'
    if (p->current_token.type == TOK_EXTENSION) {
        check_extension_def(p);
        return;
    }

    parsing_error("Unexpected token at top level. Only functions or extensions are allowed", p);
}

/**
 * @brief Rules 3 and 4: Parses top-level items until EOF
 * 
 * @param p Pointer to parser
 */
static void check_top_level_list(Parser *p) {
    while (p->current_token.type != TOK_EOF) {
        check_top_item(p);
    }
}

/**
 * @brief Parses lambda body (expression or indented block)
 * 
 * @param p Pointer to parser
 */
static void check_lambda_body(Parser *p) {
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
    }
    if (p->current_token.type == TOK_INDENT) {
        check_block(p);
    } else {
        check_expr(p);
    }
}

/**
 * @brief Parses lambda expression: (params) => body
 * 
 * @param p Pointer to parser
 */
static void check_lambda_expr(Parser *p) {
    check_token(p, TOK_LPAREN, "Expected '(' for lambda expression");
    check_param_list(p);
    check_token(p, TOK_RPAREN, "Expected ')' after lambda parameters");
    check_token(p, TOK_ARROW, "Expected '=>' in lambda expression");
    check_lambda_body(p);
}

/**
 * @brief Main function for parser
 * 
 * @param scanner Initialized scanner instance
 * @return 0 on success (exits with code 2 on syntax error)
 */
int parse(Scanner *scanner) {
    Parser p;
    p.scanner = scanner;
    p.current_token.attribute.string_val = NULL;
    p.lookahead_count = 0;
    for (int i = 0; i < LOOKAHEAD_MAX; i++) {
        p.lookahead_buf[i].attribute.string_val = NULL;
    }
    next_token(&p);

    check_prologue(&p);
    check_top_level_list(&p);
    check_token(&p, TOK_EOF, "Expected EOF at the end of the program");

    if (p.current_token.type == TOK_ID ||
        p.current_token.type == TOK_STRING_LIT ||
        p.current_token.type == TOK_INTERP_RAW) {
        free(p.current_token.attribute.string_val);
        p.current_token.attribute.string_val = NULL;
    }
    for (int i = 0; i < p.lookahead_count; i++) {
        if (p.lookahead_buf[i].type == TOK_ID ||
            p.lookahead_buf[i].type == TOK_STRING_LIT ||
            p.lookahead_buf[i].type == TOK_INTERP_RAW) {
            free(p.lookahead_buf[i].attribute.string_val);
            p.lookahead_buf[i].attribute.string_val = NULL;
        }
    }

    return 0;
}