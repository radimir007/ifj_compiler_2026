/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file expr_parser.c
 * @brief Bottom-up precedence syntax analyzer for expressions with AST construction
 * 
 * @author Markus Sedmák (xsedmam00), Radovan Psotný (xpsotnr00)
 */

#include "expr_parser.h"
#include "parser.h"
#include "token.h"
#include "ast.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>

// Forward declarations from parser.c
extern ASTNode* parse_call_or_tail(Parser *p, ASTNode* current_node);
extern ASTNode* parse_lambda_body(Parser *p);

static char* copy_str(const char* src) {
    if (src == NULL) return NULL;
    size_t len = strlen(src) + 1;
    char* dst = (char*)xmalloc(len);
    memcpy(dst, src, len);
    return dst;
}

static char* copy_str_n(const char* src, size_t n) {
    char* dst = (char*)xmalloc(n + 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
    return dst;
}

/**
 * @brief Precedence table symbols
 */
typedef enum {
    SYM_MUL_DIV,    // * /
    SYM_PLUS_MINUS, // + -
    SYM_REL,        // < <= > >=
    SYM_EQ_NOTEQ,   // == !=
    SYM_NOT,        // ! (and unary + -)
    SYM_AND,        // &&
    SYM_OR,         // ||
    SYM_LPAREN,     // (
    SYM_RPAREN,     // )
    SYM_VALUE,      // Literals, variables, lambdas, interpolated strings
    SYM_END         // End of expression ($)
} table_symbol_t;

/**
 * @brief 11x11 table for operator priorities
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

typedef enum {
    STACK_SYMBOL,   // Terminal symbol or $
    STACK_EXPR,     // Reduced expression holding ASTNode*
    STACK_MARKER    // Handle marker ('<')
} stack_type_t;

typedef struct {
    stack_type_t type;
    table_symbol_t symbol;
    TokenType tok_type;
    int line;
    ASTNode* node;
} stack_item_t;

typedef struct {
    stack_item_t *items;
    int top;
    int capacity;
} expr_stack_t;

static void expr_stack_init(expr_stack_t *stack) {
    stack->capacity = 16;
    stack->top = -1;
    stack->items = (stack_item_t*)xmalloc(stack->capacity * sizeof(stack_item_t));
}

static void expr_stack_push(expr_stack_t *stack, stack_item_t item) {
    if (stack->top + 1 >= stack->capacity) {
        stack->capacity *= 2;
        stack->items = (stack_item_t*)xrealloc(stack->items, stack->capacity * sizeof(stack_item_t));
    }
    stack->top++;
    stack->items[stack->top] = item;
}

static void expr_stack_destroy(expr_stack_t *stack) {
    if (stack->items != NULL) {
        free(stack->items);
        stack->items = NULL;
    }
    stack->top = -1;
    stack->capacity = 0;
}

static int expr_stack_top_symbol_index_finder(expr_stack_t *stack) {
    for (int i = stack->top; i >= 0; i--) {
        if (stack->items[i].type == STACK_SYMBOL) {
            return i;
        }
    }
    return -1;
}

static void expr_stack_insert_marker(expr_stack_t *stack) {
    if (stack->top + 1 >= stack->capacity) {
        stack->capacity *= 2;
        stack->items = (stack_item_t*)xrealloc(stack->items, stack->capacity * sizeof(stack_item_t));
    }

    int index = expr_stack_top_symbol_index_finder(stack);
    int index_for_marker = index + 1;
    for (int i = stack->top; i >= index_for_marker; i--) {
        stack->items[i + 1] = stack->items[i];
    }
    stack->top++;
    memset(&stack->items[index_for_marker], 0, sizeof(stack_item_t));
    stack->items[index_for_marker].type = STACK_MARKER;
}

static void expr_error(const char *msg, Parser *p) {
    fprintf(stderr, "Syntax Error (Line %d, Col %d): %s\n",
            p->current_token.line, p->current_token.col, msg);
    exit(2);
}

/**
 * @brief Helper to parse data types inside lambda parameter lists: (x: Int) => ...
 */
static Type* parse_lambda_param_type(Parser *p) {
    Type* t = (Type*)xmalloc(sizeof(Type));
    memset(t, 0, sizeof(Type));

    if (p->current_token.type == TOK_INT) { next_token(p); t->kind = TYPE_INT; return t; }
    if (p->current_token.type == TOK_DOUBLE) { next_token(p); t->kind = TYPE_DOUBLE; return t; }
    if (p->current_token.type == TOK_STRING) { next_token(p); t->kind = TYPE_STRING; return t; }
    if (p->current_token.type == TOK_UNIT) { next_token(p); t->kind = TYPE_UNIT; return t; }
    if (p->current_token.type == TOK_BOOLEAN) { next_token(p); t->kind = TYPE_BOOL; return t; }

    if (p->current_token.type == TOK_LPAREN) {
        next_token(p);
        t->kind = TYPE_FUNC;
        if (p->current_token.type != TOK_RPAREN) {
            Type* first = parse_lambda_param_type(p);
            t->param_types = (Type**)xrealloc(t->param_types, sizeof(Type*) * (t->param_count + 1));
            t->param_types[t->param_count++] = first;
            while (p->current_token.type == TOK_COMMA) {
                next_token(p);
                Type* next_p = parse_lambda_param_type(p);
                t->param_types = (Type**)xrealloc(t->param_types, sizeof(Type*) * (t->param_count + 1));
                t->param_types[t->param_count++] = next_p;
            }
        }
        if (p->current_token.type != TOK_RPAREN) expr_error("Expected ')' in function type", p);
        next_token(p);
        if (p->current_token.type != TOK_ARROW) expr_error("Expected '=>' in function type", p);
        next_token(p);
        t->return_type = parse_lambda_param_type(p);
        return t;
    }

    free(t);
    expr_error("Expected valid parameter type in lambda", p);
    return NULL;
}

/**
 * @brief Finishes parsing lambda parameters after first `id :` has been seen
 */
static ASTNode* finish_lambda_from_first_param(Parser *p, char* first_param_name, int line) {
    ParamList params = { .param_count = 0, .param_types = NULL, .param_names = NULL };

    // Consume ':' of the first parameter
    next_token(p);
    Type* first_type = parse_lambda_param_type(p);

    params.param_names = (char**)xrealloc(params.param_names, sizeof(char*) * 1);
    params.param_types = (Type**)xrealloc(params.param_types, sizeof(Type*) * 1);
    params.param_names[0] = first_param_name;
    params.param_types[0] = first_type;
    params.param_count = 1;

    while (p->current_token.type == TOK_COMMA) {
        next_token(p);
        if (p->current_token.type == TOK_RPAREN) break; // trailing comma

        if (p->current_token.type != TOK_ID) expr_error("Expected parameter name in lambda", p);
        char* pname = copy_str(p->current_token.attribute.string_val);
        next_token(p);

        if (p->current_token.type != TOK_COLON) expr_error("Expected ':' after lambda parameter name", p);
        next_token(p);
        Type* ptype = parse_lambda_param_type(p);

        params.param_names = (char**)xrealloc(params.param_names, sizeof(char*) * (params.param_count + 1));
        params.param_types = (Type**)xrealloc(params.param_types, sizeof(Type*) * (params.param_count + 1));
        params.param_names[params.param_count] = pname;
        params.param_types[params.param_count] = ptype;
        params.param_count++;
    }

    if (p->current_token.type != TOK_RPAREN) expr_error("Expected ')' after lambda parameters", p);
    next_token(p);

    if (p->current_token.type != TOK_ARROW) expr_error("Expected '=>' in lambda expression", p);
    next_token(p);

    ASTNode* body = parse_lambda_body(p);
    return ast_new_lambda(params, body, line);
}

/**
 * @brief Hook for parsing embedded `${expr}` inside interpolated string (INTERPOLATEDS)
 */
static ASTNode* parse_embedded_expr(const char* expr_src, int line) {
    size_t len = strlen(expr_src);
    if (len == 0) {
        fprintf(stderr, "Syntax Error (Line %d): Empty expression in string interpolation '${}'\n", line);
        exit(2);
    }

    FILE* f = fmemopen((void*)expr_src, len, "r");
    if (f == NULL) {
        fprintf(stderr, "Internal Error: fmemopen failed\n");
        exit(99);
    }

    // Create new sub-scanner for the expression inside
    Scanner sub_scanner;
    scanner_init(&sub_scanner, f);
    sub_scanner.current_line = line; // Conserve correct line number in case of errors

    Parser sub_p = { .scanner = &sub_scanner };
    sub_p.current_token.type = TOK_EOF;
    sub_p.current_token.attribute.string_val = NULL;
    next_token(&sub_p);

    ASTNode* res = parse_expr(&sub_p);

    // Check if the whole expression in braces was processed
    if (sub_p.current_token.type != TOK_EOF) {
        expr_error("Unexpected token inside string interpolation '${...}'", &sub_p);
    }

    scanner_buffer_destroy(&sub_scanner);
    fclose(f);
    return res;
}

/**
 * @brief Splits raw `s"..."` string into AST_INTERP_STR parts (INTERPOLATEDS)
 */
static ASTNode* build_interp_string_node(const char* raw, int line) {
    ASTNode* interp = ast_new_interp_str(line);
    size_t len = strlen(raw);
    size_t i = 0;

    char* buf = (char*)xmalloc(len + 1);
    size_t buf_len = 0;

    while (i < len) {
        if (raw[i] == '$') {
            if (i + 1 < len && raw[i + 1] == '$') {
                // Escaped dollar '$$' -> literal '$'
                buf[buf_len++] = '$';
                i += 2;
            } else if (i + 1 < len && raw[i + 1] == '{') {
                // Flush accumulated text literal
                if (buf_len > 0) {
                    buf[buf_len] = '\0';
                    ast_interp_add_part(interp, ast_new_literal_string(copy_str(buf), line));
                    buf_len = 0;
                }
                i += 2; // skip "${"
                size_t start = i;
                int brace_depth = 1;
                while (i < len && brace_depth > 0) {
                    if (raw[i] == '{') brace_depth++;
                    else if (raw[i] == '}') brace_depth--;
                    if (brace_depth > 0) i++;
                }
                char* sub_code = copy_str_n(raw + start, i - start);
                ast_interp_add_part(interp, parse_embedded_expr(sub_code, line));
                free(sub_code);
                if (i < len && raw[i] == '}') i++;
            } else if (i + 1 < len && (isalpha((unsigned char)raw[i + 1]) || raw[i + 1] == '_')) {
                // Flush accumulated text literal
                if (buf_len > 0) {
                    buf[buf_len] = '\0';
                    ast_interp_add_part(interp, ast_new_literal_string(copy_str(buf), line));
                    buf_len = 0;
                }
                i++; // skip '$'
                size_t start = i;
                while (i < len && (isalnum((unsigned char)raw[i]) || raw[i] == '_')) {
                    i++;
                }
                char* id_name = copy_str_n(raw + start, i - start);
                ast_interp_add_part(interp, ast_new_ident(id_name, line));
            } else {
                buf[buf_len++] = raw[i++];
            }
        } else {
            buf[buf_len++] = raw[i++];
        }
    }

    if (buf_len > 0 || interp->data.interp_str.part_count == 0) {
        buf[buf_len] = '\0';
        ast_interp_add_part(interp, ast_new_literal_string(copy_str(buf), line));
    }

    free(buf);
    return interp;
}

/**
 * @brief Creates leaf ASTNode from current value token BEFORE next_token() frees string_val
 */
static ASTNode* create_leaf_node_from_token(Token* tok) {
    switch (tok->type) {
        case TOK_INT_LIT:
            return ast_new_literal_int(tok->attribute.int_val, tok->line);
        case TOK_DOUBLE_LIT:
            return ast_new_literal_double(tok->attribute.double_val, tok->line);
        case TOK_STRING_LIT:
            return ast_new_literal_string(copy_str(tok->attribute.string_val), tok->line);
        case TOK_INTERP_RAW:
            return build_interp_string_node(tok->attribute.string_val, tok->line);
        case TOK_UNIT_LIT:
            return ast_new_literal_unit(tok->line);
        case TOK_TRUE:
            return ast_new_literal_boolean(true, tok->line);
        case TOK_FALSE:
            return ast_new_literal_boolean(false, tok->line);
        case TOK_ID:
            return ast_new_ident(copy_str(tok->attribute.string_val), tok->line);
        default:
            return NULL;
    }
}

static bool token_to_symbol(TokenType type, bool expect_operand, table_symbol_t *symbol) {
    switch (type) {
        case TOK_INT_LIT:
        case TOK_DOUBLE_LIT:
        case TOK_STRING_LIT:
        case TOK_INTERP_RAW:
        case TOK_UNIT_LIT:
        case TOK_TRUE:
        case TOK_FALSE:
        case TOK_ID:
        case TOK_INTERP_START:
            *symbol = SYM_VALUE;
            return true;
        case TOK_PLUS:
        case TOK_MINUS:
            *symbol = expect_operand ? SYM_NOT : SYM_PLUS_MINUS;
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

static OperatorKind map_binary_operator(TokenType tok_type, Parser *p) {
    switch (tok_type) {
        case TOK_PLUS:  return OP_ADD;
        case TOK_MINUS: return OP_SUB;
        case TOK_STAR:  return OP_MUL;
        case TOK_SLASH: return OP_DIV;
        case TOK_EQ:    return OP_EQ;
        case TOK_NEQ:   return OP_NEQ;
        case TOK_LT:    return OP_LT;
        case TOK_LE:    return OP_LTE;
        case TOK_GT:    return OP_GT;
        case TOK_GE:    return OP_GTE;
        case TOK_AND:   return OP_AND;
        case TOK_OR:    return OP_OR;
        default:
            expr_error("Unknown binary operator", p);
            return OP_ADD;
    }
}

/**
 * @brief Reduces symbols after '<' marker into a single STACK_EXPR holding ASTNode*
 */
static void verify_and_combine(expr_stack_t *stack, Parser *p) {
    if (stack->top < 0) {
        expr_error("Syntax error: No items to combine", p);
    }

    int marker_index = -1;
    for (int i = stack->top; i >= 0; i--) {
        if (stack->items[i].type == STACK_MARKER) {
            marker_index = i;
            break;
        }
    }

    if (marker_index == -1 || marker_index + 1 > stack->top) {
        expr_error("Syntax error: Invalid reduction on stack", p);
    }
    
    int count = stack->top - marker_index;
    ASTNode* result_node = NULL;

    if (count == 1) {
        // Value: literal or variable
        stack_item_t val_item = stack->items[marker_index + 1];
        if (val_item.type != STACK_SYMBOL || val_item.symbol != SYM_VALUE) {
            expr_error("Expected value in expression", p);
        }
        result_node = val_item.node;

    } else if (count == 2) {
        stack_item_t first = stack->items[marker_index + 1];
        stack_item_t second = stack->items[marker_index + 2];

        // Unit literal: ()
        if (first.type == STACK_SYMBOL && first.symbol == SYM_LPAREN &&
            second.type == STACK_SYMBOL && second.symbol == SYM_RPAREN) {
            result_node = ast_new_literal_unit(first.line);
        }
        // Unary operation: !expr, -expr, +expr
        else if (first.type == STACK_SYMBOL && first.symbol == SYM_NOT &&
                 second.type == STACK_EXPR) {
            if (first.tok_type == TOK_NEG) {
                result_node = ast_new_unary_op(OP_NOT, second.node, first.line);
            } else if (first.tok_type == TOK_MINUS) {
                result_node = ast_new_unary_op(OP_NEG, second.node, first.line);
            } else if (first.tok_type == TOK_PLUS) {
                result_node = second.node; // unary '+' leaves value unchanged
            } else {
                expr_error("Invalid unary operator", p);
            }
        } else {
            expr_error("Invalid syntax in expression", p);
        }

    } else if (count == 3) {
        stack_item_t first = stack->items[marker_index + 1];
        stack_item_t second = stack->items[marker_index + 2];
        stack_item_t third = stack->items[marker_index + 3];

        // Parentheses: ( expression )
        if (first.type == STACK_SYMBOL && first.symbol == SYM_LPAREN &&
            second.type == STACK_EXPR &&
            third.type == STACK_SYMBOL && third.symbol == SYM_RPAREN) {
            result_node = second.node;
        }
        // Binary operation: expression op expression
        else if (first.type == STACK_EXPR &&
                 second.type == STACK_SYMBOL &&
                 (second.symbol == SYM_PLUS_MINUS ||
                  second.symbol == SYM_MUL_DIV ||
                  second.symbol == SYM_REL ||
                  second.symbol == SYM_EQ_NOTEQ ||
                  second.symbol == SYM_AND ||
                  second.symbol == SYM_OR) &&
                 third.type == STACK_EXPR) {
            OperatorKind op = map_binary_operator(second.tok_type, p);
            result_node = ast_new_bin_op(op, first.node, third.node, second.line);
        } else {
            expr_error("Invalid syntax in expression", p);
        }
    } else {
        expr_error("Invalid expression syntax", p);
    }

    // Handle chained dot extension method calls on parenthesized expressions, e.g., (a + b).twice
    if (p->current_token.type == TOK_DOT) {
        result_node = parse_call_or_tail(p, result_node);
    }

    // Replace marker and reduced items with single STACK_EXPR
    stack->items[marker_index].type = STACK_EXPR;
    stack->items[marker_index].node = result_node;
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
 * @param p Pointer to parser
 * @return Root ASTNode* of the parsed expression (exits with code 2 on syntax error)
 */
ASTNode* parse_expr(Parser *p) {
    expr_stack_t stack;
    expr_stack_init(&stack);

    stack_item_t end_marker = {
        .type = STACK_SYMBOL,
        .symbol = SYM_END,
        .tok_type = TOK_EOF,
        .line = p->current_token.line,
        .node = NULL
    };
    expr_stack_push(&stack, end_marker);

    int paren_depth = 0;
    bool expect_operand = true;

    while (true) {
        int top_index = expr_stack_top_symbol_index_finder(&stack);
        if (top_index == -1) {
            expr_stack_destroy(&stack);
            expr_error("No terminal symbol found on stack", p);
        }
        table_symbol_t top_symbol = stack.items[top_index].symbol;

        // Disambiguate `(params) => body` (LAMBDAS) vs `()` (Unit) vs `(expr)` when expecting operand
        if (expect_operand && p->current_token.type == TOK_LPAREN) {
            int lparen_line = p->current_token.line;
            next_token(p); // consume '('

            if (p->current_token.type == TOK_RPAREN) {
                next_token(p); // consume ')'
                ASTNode* node = NULL;
                if (p->current_token.type == TOK_ARROW) {
                    // 0-parameter lambda: () => body
                    next_token(p);
                    ParamList empty_params = { .param_count = 0, .param_types = NULL, .param_names = NULL };
                    ASTNode* body = parse_lambda_body(p);
                    node = ast_new_lambda(empty_params, body, lparen_line);
                } else {
                    // Unit literal: ()
                    node = ast_new_literal_unit(lparen_line);
                    if (p->current_token.type == TOK_DOT) {
                        node = parse_call_or_tail(p, node);
                    }
                }
                stack_item_t expr_item = { .type = STACK_EXPR, .line = lparen_line, .node = node };
                expr_stack_push(&stack, expr_item);
                expect_operand = false;
                continue;
            } else if (p->current_token.type == TOK_ID) {
                int id_line = p->current_token.line;
                char* id_name = copy_str(p->current_token.attribute.string_val);
                next_token(p); // consume ID

                if (p->current_token.type == TOK_COLON) {
                    // Lambda with parameters: (id: Type, ...) => body
                    ASTNode* lambda_node = finish_lambda_from_first_param(p, id_name, lparen_line);
                    stack_item_t expr_item = { .type = STACK_EXPR, .line = lparen_line, .node = lambda_node };
                    expr_stack_push(&stack, expr_item);
                    expect_operand = false;
                    continue;
                } else {
                    // Parenthesized expression starting with an identifier: (id ...)
                    expr_stack_insert_marker(&stack);
                    stack_item_t lparen_item = {
                        .type = STACK_SYMBOL,
                        .symbol = SYM_LPAREN,
                        .tok_type = TOK_LPAREN,
                        .line = lparen_line,
                        .node = NULL
                    };
                    expr_stack_push(&stack, lparen_item);
                    paren_depth++;

                    ASTNode* ident_node = ast_new_ident(id_name, id_line);
                    if (p->current_token.type == TOK_LPAREN || p->current_token.type == TOK_DOT) {
                        ident_node = parse_call_or_tail(p, ident_node);
                    }
                    stack_item_t expr_item = { .type = STACK_EXPR, .line = id_line, .node = ident_node };
                    expr_stack_push(&stack, expr_item);
                    expect_operand = false;
                    continue;
                }
            } else {
                // Standard parenthesized expression: ((...), (1 + 2), (!flag), ...)
                expr_stack_insert_marker(&stack);
                stack_item_t lparen_item = {
                    .type = STACK_SYMBOL,
                    .symbol = SYM_LPAREN,
                    .tok_type = TOK_LPAREN,
                    .line = lparen_line,
                    .node = NULL
                };
                expr_stack_push(&stack, lparen_item);
                paren_depth++;
                expect_operand = true;
                continue;
            }
        }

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
            expr_stack_insert_marker(&stack);

            ASTNode* leaf = NULL;
            if (current_symbol == SYM_VALUE) {
                leaf = create_leaf_node_from_token(&p->current_token);
            }

            stack_item_t item = {
                .type = STACK_SYMBOL,
                .symbol = current_symbol,
                .tok_type = p->current_token.type,
                .line = p->current_token.line,
                .node = leaf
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
            
            // Interpolated string: parse internal fragments and build AST_INTERP_STR node
            if (item.tok_type == TOK_INTERP_START) {
                ASTNode* interp_node = ast_new_interp_str(item.line);

                while (p->current_token.type != TOK_INTERP_END && p->current_token.type != TOK_EOF) {
                    if (p->current_token.type == TOK_INTERP_RAW) {
                        char* raw_copy = copy_str(p->current_token.attribute.string_val);
                        ASTNode* raw_node = ast_new_literal_string(raw_copy, p->current_token.line);
                        ast_interp_add_part(interp_node, raw_node);
                        next_token(p);
                    } else if (p->current_token.type == TOK_DOLLAR) {
                        int dollar_line = p->current_token.line;
                        next_token(p);
                        if (p->current_token.type != TOK_ID) {
                            ast_free(interp_node);
                            expr_stack_destroy(&stack);
                            expr_error("Expected identifier after '$' in interpolated string", p);
                        }
                        char* id_copy = copy_str(p->current_token.attribute.string_val);
                        ASTNode* ident_node = ast_new_ident(id_copy, dollar_line);
                        ast_interp_add_part(interp_node, ident_node);
                        next_token(p);
                    } else if (p->current_token.type == TOK_LBRACE) {
                        next_token(p);
                        ASTNode* inner_expr = parse_expr(p);
                        ast_interp_add_part(interp_node, inner_expr);
                        if (p->current_token.type != TOK_RBRACE) {
                            ast_free(interp_node);
                            expr_stack_destroy(&stack);
                            expr_error("Expected '}' after expression in interpolated string", p);
                        }
                        next_token(p);
                    } else {
                        ast_free(interp_node);
                        expr_stack_destroy(&stack);
                        expr_error("Unexpected token in interpolated string", p);
                    }
                }

                if (p->current_token.type != TOK_INTERP_END) {
                    ast_free(interp_node);
                    expr_stack_destroy(&stack);
                    expr_error("Expected end of interpolated string", p);
                }
                next_token(p); // consume TOK_INTERP_END

                stack.items[stack.top].node = interp_node;
                item.node = interp_node;
                expect_operand = false;
            }

            // Handle function call `(args)` or extension method call `.method(args)` (FUNEXP, EXTKW, PARAMLISTS)
            if (item.symbol == SYM_VALUE && (p->current_token.type == TOK_LPAREN || p->current_token.type == TOK_DOT)) {
                if (item.tok_type != TOK_ID && p->current_token.type == TOK_LPAREN) {
                    expr_stack_destroy(&stack);
                    expr_error("Cannot call a non-identifier literal as a function", p);
                }
                ASTNode* call_node = parse_call_or_tail(p, item.node);
                stack.items[stack.top - 1].type = STACK_EXPR;
                stack.items[stack.top - 1].node = call_node;
                stack.top--;
            }
        } else if (action == '=') {
            expect_operand = false;
            stack_item_t item = {
                .type = STACK_SYMBOL,
                .symbol = current_symbol,
                .tok_type = p->current_token.type,
                .line = p->current_token.line,
                .node = NULL
            };
            expr_stack_push(&stack, item);

            paren_depth--;
            next_token(p);
        } else if (action == '>') {
            verify_and_combine(&stack, p);
        } else {
            expr_stack_destroy(&stack);
            expr_error("Syntax error in expression", p);
        }
    }

    ASTNode* root_expr = stack.items[1].node;
    expr_stack_destroy(&stack);
    return root_expr;
}