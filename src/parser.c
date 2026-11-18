/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file parser.c
 * @brief Recursive descent syntax analyzer (LL parser) with AST construction
 * 
 * @author Markus Sedmák (xsedmam00), Radovan Psotný (xpsotnr00)
 */

#include "parser.h"
#include "ast.h"
#include "utils.h"
#include "expr_parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Helper to safely duplicate string onto heap before next_token() frees it
 */
static char* copy_string(const char* src) {
    if (src == NULL) {
        return NULL;
    }
    size_t len = strlen(src) + 1;
    char* dst = (char*)xmalloc(len);
    memcpy(dst, src, len);
    return dst;
}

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
 * @brief Allocates a new Type node
 */
static Type* new_type(TypeKind kind) {
    Type* t = (Type*)xmalloc(sizeof(Type));
    memset(t, 0, sizeof(Type));
    t->kind = kind;
    return t;
}

/**
 * @brief Rules 58 to 63: Parses data types (Int, Double, String, Unit, Boolean, or function)
 * 
 * @param p Pointer to parser
 * @return Allocated Type structure
 */
static Type* parse_type(Parser *p) {
    // Basic types (Rules 58 to 62)
    if (p->current_token.type == TOK_INT) {
        next_token(p);
        return new_type(TYPE_INT);
    }
    if (p->current_token.type == TOK_DOUBLE) {
        next_token(p);
        return new_type(TYPE_DOUBLE);
    }
    if (p->current_token.type == TOK_STRING) {
        next_token(p);
        return new_type(TYPE_STRING);
    }
    if (p->current_token.type == TOK_UNIT) {
        next_token(p);
        return new_type(TYPE_UNIT);
    }
    if (p->current_token.type == TOK_BOOLEAN) {
        next_token(p);
        return new_type(TYPE_BOOL);
    }

    // Rule 63: Function type for LAMBDAS: (T1, T2) => R
    if (p->current_token.type == TOK_LPAREN) {
        next_token(p);

        Type* func_type = new_type(TYPE_FUNC);
        func_type->param_count = 0;
        func_type->param_types = NULL;

        if (p->current_token.type != TOK_RPAREN) {
            Type* first_param = parse_type(p);
            func_type->param_types = (Type**)xrealloc(func_type->param_types, sizeof(Type*) * (func_type->param_count + 1));
            func_type->param_types[func_type->param_count++] = first_param;

            while (p->current_token.type == TOK_COMMA) {
                next_token(p);
                Type* next_param = parse_type(p);
                func_type->param_types = (Type**)xrealloc(func_type->param_types, sizeof(Type*) * (func_type->param_count + 1));
                func_type->param_types[func_type->param_count++] = next_param;
            }
        }
        
        check_token(p, TOK_RPAREN, "Expected ')' in function type");
        check_token(p, TOK_ARROW, "Expected '=>' in function type");
        func_type->return_type = parse_type(p);
        return func_type;
    }

    parsing_error("Expected valid data type (Int, Double, String, Unit, Boolean, or function type)", p);
    return NULL;
}

/**
 * @brief Rule 51: Parses parameter: id : type
 * 
 * @param p Pointer to parser
 * @param out_name Output parameter name
 * @param out_type Output parameter type
 */
static void parse_param(Parser *p, char** out_name, Type** out_type) {
    if (p->current_token.type != TOK_ID) {
        parsing_error("Expected parameter name", p);
    }
    *out_name = copy_string(p->current_token.attribute.string_val);
    next_token(p);

    check_token(p, TOK_COLON, "Expected ':' after parameter name");
    *out_type = parse_type(p);
}

/**
 * @brief Rules 49, 50, 52, 53: Parses parameters: (param, param, ...)
 * 
 * @param p Pointer to parser
 * @return Populated ParamList structure
 */
static ParamList parse_param_list(Parser *p) {
    ParamList list;
    list.param_count = 0;
    list.param_types = NULL;
    list.param_names = NULL;
    list.param_symbols = NULL;

    // Rule 50: Empty parameter list: ()
    if (p->current_token.type == TOK_RPAREN) {
        return list;
    }

    // Rule 49: First parameter
    char* name = NULL;
    Type* type = NULL;
    parse_param(p, &name, &type);

    list.param_names = (char**)xrealloc(list.param_names, sizeof(char*) * (list.param_count + 1));
    list.param_types = (Type**)xrealloc(list.param_types, sizeof(Type*) * (list.param_count + 1));
    list.param_symbols = (Symbol**)xrealloc(list.param_symbols, sizeof(Symbol*) * (list.param_count + 1));
    list.param_names[list.param_count] = name;
    list.param_types[list.param_count] = type;
    list.param_symbols[list.param_count] = NULL;
    list.param_count++;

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

        parse_param(p, &name, &type);
        list.param_names = (char**)xrealloc(list.param_names, sizeof(char*) * (list.param_count + 1));
        list.param_types = (Type**)xrealloc(list.param_types, sizeof(Type*) * (list.param_count + 1));
        list.param_symbols = (Symbol**)xrealloc(list.param_symbols, sizeof(Symbol*) * (list.param_count + 1));
        list.param_names[list.param_count] = name;
        list.param_types[list.param_count] = type;
        list.param_symbols[list.param_count] = NULL;
        list.param_count++;
    }

    return list;
}

/**
 * @brief Rules 10 and 11: Parses parameter lists for functions (PARAMLISTS)
 * 
 * @param p Pointer to parser
 * @param out_list_count Output count of parameter lists
 * @return Array of ParamList structures (NULL if 0 lists)
 */
static ParamList* parse_func_params(Parser *p, int* out_list_count) {
    ParamList* lists = NULL;
    int count = 0;

    while (p->current_token.type == TOK_LPAREN) {
        next_token(p);
        ParamList single_list = parse_param_list(p);
        check_token(p, TOK_RPAREN, "Expected ')' after parameters");

        lists = (ParamList*)xrealloc(lists, sizeof(ParamList) * (count + 1));
        lists[count++] = single_list;
    }

    *out_list_count = count;
    return lists;
}

/**
 * @brief Rules 47 and 48: Skips newline if present
 * 
 * @param p Pointer to parser
 */
static void skip_optional_newline(Parser *p) {
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
    }
}

/**
 * @brief Rules 45 and 46: Parses optional return/variable type (: type)
 * 
 * @param p Pointer to parser
 * @return Type* if present, otherwise NULL
 */
static Type* parse_optional_type(Parser *p) {
    if (p->current_token.type == TOK_COLON) {
        next_token(p);
        return parse_type(p);
    }
    return NULL;
}

static ASTNode* parse_block(Parser *p);
static ASTNode* parse_else_part(Parser *p);

/**
 * @brief Rule 17: Parses variable definition (val or var)
 * 
 * @param p Pointer to parser
 * @return AST_VAR_DECL node
 */
static ASTNode* parse_var_def(Parser *p) {
    int line = p->current_token.line;
    bool is_mutable = (p->current_token.type == TOK_VAR);
    next_token(p); // consume 'val' or 'var'

    if (p->current_token.type != TOK_ID) {
        parsing_error("Expected variable name after 'val' or 'var'", p);
    }
    char* var_name = copy_string(p->current_token.attribute.string_val);
    next_token(p);

    Type* decl_type = parse_optional_type(p);
    check_token(p, TOK_ASSIGN, "Expected '=' in variable definition");
    ASTNode* init_expr = parse_expr(p);

    return ast_new_var_decl(var_name, is_mutable, decl_type, init_expr, line);
}

/**
 * @brief Rules 26 and 27: Parses else-if or else block
 * 
 * @param p Pointer to parser
 * @param line Line number of 'else' token
 * @return AST_IF (for else-if) or AST_BLOCK (for else)
 */
static ASTNode* parse_else_continue(Parser *p, int line) {
    if (p->current_token.type == TOK_IF) {
        int elif_line = p->current_token.line;
        next_token(p);
        ASTNode* cond = parse_expr(p);
        check_token(p, TOK_THEN, "Expected 'then' after 'if' condition in else-if"); 
        check_token(p, TOK_NEWLINE, "Expected newline after 'then' in else-if");
        ASTNode* then_br = parse_block(p);
        ASTNode* else_br = parse_else_part(p);
        return ast_new_if(cond, then_br, else_br, elif_line);
    } else {
        (void)line;
        check_token(p, TOK_NEWLINE, "Expected newline after 'else'");
        return parse_block(p);
    }
}

/**
 * @brief Rules 24 and 25: Parses optional else branch
 * 
 * @param p Pointer to parser
 * @return AST_IF, AST_BLOCK, or NULL
 */
static ASTNode* parse_else_part(Parser *p) {
    if (p->current_token.type == TOK_ELSE) {
        int line = p->current_token.line;
        next_token(p);
        return parse_else_continue(p, line);
    }
    return NULL;
}

/**
 * @brief Rule 18: Parses if-then-else statement
 * 
 * @param p Pointer to parser
 * @return AST_IF node
 */
static ASTNode* parse_if_stat(Parser *p) {
    int line = p->current_token.line;
    next_token(p); // consume 'if'
    ASTNode* cond = parse_expr(p);
    check_token(p, TOK_THEN, "Expected 'then' after 'if' condition");
    check_token(p, TOK_NEWLINE, "Expected newline after 'then'");
    ASTNode* then_br = parse_block(p);
    ASTNode* else_br = parse_else_part(p);
    return ast_new_if(cond, then_br, else_br, line);
}

/**
 * @brief Rule 19: Parses while loop
 * 
 * @param p Pointer to parser
 * @return AST_WHILE node
 */
static ASTNode* parse_while_stat(Parser *p) {
    int line = p->current_token.line;
    check_token(p, TOK_WHILE, "Expected 'while' for while loop");
    ASTNode* cond = parse_expr(p);
    check_token(p, TOK_DO, "Expected 'do' after 'while' condition");
    check_token(p, TOK_NEWLINE, "Expected newline after 'do'");
    ASTNode* body = parse_block(p);
    return ast_new_while(cond, body, line);
}

/**
 * @brief Rule 23: Parses optional return expression
 * 
 * @param p Pointer to parser
 * @return ASTNode* expression or NULL
 */
static ASTNode* parse_opt_expr(Parser *p) {
    if (p->current_token.type != TOK_NEWLINE &&
        p->current_token.type != TOK_DEDENT &&
        p->current_token.type != TOK_SEMICOLON &&
        p->current_token.type != TOK_EOF) {
        return parse_expr(p);
    }
    return NULL;
}

/**
 * @brief Rules 56 and 57: Parses next argument after comma
 */
static void parse_arg_next(Parser *p, ASTNode*** args, int* arg_count) {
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
        
        ASTNode* arg = parse_expr(p);
        *args = (ASTNode**)xrealloc(*args, sizeof(ASTNode*) * (*arg_count + 1));
        (*args)[(*arg_count)++] = arg;
        parse_arg_next(p, args, arg_count);
    }
}

/**
 * @brief Rules 54 and 55: Parses argument list inside parentheses
 */
static void parse_arg_list(Parser *p, ASTNode*** out_args, int* out_arg_count) {
    *out_args = NULL;
    *out_arg_count = 0;

    // Rule 55: Empty argument list: ()
    if (p->current_token.type == TOK_RPAREN) {
        return;
    }

    // Rule 54: First argument followed by next arguments
    ASTNode* first_arg = parse_expr(p);
    *out_args = (ASTNode**)xrealloc(*out_args, sizeof(ASTNode*) * (*out_arg_count + 1));
    (*out_args)[(*out_arg_count)++] = first_arg;
    parse_arg_next(p, out_args, out_arg_count);
}

/**
 * @brief Parses function call arguments or chained dot calls: (args)(args)... or .id(args)...
 * 
 * @param p Pointer to parser
 * @param current_node Current AST node (initially AST_IDENT with base_name)
 * @return Resulting AST_IDENT, AST_CALL, or AST_METHOD_CALL node
 */
ASTNode* parse_call_or_tail(Parser *p, ASTNode* current_node) {
    if (p->current_token.type == TOK_LPAREN) {
        // Convert initial AST_IDENT to AST_CALL on the first '('
        if (current_node->kind == AST_IDENT) {
            char* name = current_node->data.ident.name;
            int line = current_node->line;
            free(current_node); // free only wrapper, ownership of 'name' moves to AST_CALL
            current_node = ast_new_call(name, line);
        }

        next_token(p); // consume '('
        ASTNode** args = NULL;
        int arg_count = 0;
        parse_arg_list(p, &args, &arg_count);
        check_token(p, TOK_RPAREN, "Expected ')' after function call arguments");

        ast_call_add_arglist(current_node, args, arg_count);
        return parse_call_or_tail(p, current_node);

    } else if (p->current_token.type == TOK_DOT) {
        int line = p->current_token.line;
        next_token(p); // consume '.'

        if (p->current_token.type != TOK_ID) {
            parsing_error("Expected identifier after '.'", p);
        }
        char* method_name = copy_string(p->current_token.attribute.string_val);
        next_token(p);

        ASTNode* method_node = ast_new_method_call(current_node, method_name, line);
        return parse_call_or_tail(p, method_node);
    }

    return current_node;
}

/**
 * @brief Rules 17 to 23: Parses a single statement in a block
 * 
 * @param p Pointer to parser
 * @return ASTNode* statement, or NULL for empty lines / semicolons
 */
static ASTNode* parse_statement(Parser *p) {
    // Rule 21: Empty newline inside a block
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
        return NULL;
    }

    // Semicolon statement separator
    if (p->current_token.type == TOK_SEMICOLON) {
        next_token(p);
        return NULL;
    }

    // Rule 17: Variable definition (val or var)
    if (p->current_token.type == TOK_VAL || p->current_token.type == TOK_VAR) {
        return parse_var_def(p);
    }

    // Rule 23: Return statement
    if (p->current_token.type == TOK_RETURN) {
        int line = p->current_token.line;
        next_token(p);
        ASTNode* ret_expr = parse_opt_expr(p);
        return ast_new_return(ret_expr, line);
    }

    // Rule 19: While loop
    if (p->current_token.type == TOK_WHILE) {
        return parse_while_stat(p);
    }

    // Rule 18: If-then-else branch
    if (p->current_token.type == TOK_IF) {
        return parse_if_stat(p);
    }

    // Rule 22 & 20: Assignment or standalone expression starting with an identifier
    if (p->current_token.type == TOK_ID) {
        if (peek_token(p).type == TOK_ASSIGN) {
            int line = p->current_token.line;
            char* id_name = copy_string(p->current_token.attribute.string_val);
            next_token(p); // consume ID
            next_token(p); // consume '='
            ASTNode* val_expr = parse_expr(p);
            return ast_new_assign(id_name, val_expr, line);
        }
        return parse_expr(p);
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
        return parse_expr(p);
    }

    parsing_error("Unexpected token in statement", p);
    return NULL;
}

/**
 * @brief Parses statements in a block until dedent or EOF
 * 
 * @param p Pointer to parser
 * @param block Target AST_BLOCK node
 */
static void parse_stat_list(Parser *p, ASTNode* block) {
    while (p->current_token.type != TOK_DEDENT && p->current_token.type != TOK_EOF) {
        ASTNode* stmt = parse_statement(p);
        if (stmt != NULL) {
            ast_block_add(block, stmt);
        }
    }
}

/**
 * @brief Parses indented block: INDENT statements DEDENT
 * 
 * @param p Pointer to parser
 * @return AST_BLOCK node
 */
static ASTNode* parse_block(Parser *p) {
    int line = p->current_token.line;
    check_token(p, TOK_INDENT, "Expected indented block after header");

    ASTNode* block = ast_new_block(line);
    ASTNode* first_stmt = parse_statement(p);
    if (first_stmt != NULL) {
        ast_block_add(block, first_stmt);
    }
    parse_stat_list(p, block);

    check_token(p, TOK_DEDENT, "Expected dedent after block");
    return block;
}

/**
 * @brief Rules 12 and 13: Parses function body (block or expression)
 * 
 * @param p Pointer to parser
 * @return AST_BLOCK or expression ASTNode*
 */
static ASTNode* parse_func_body(Parser *p) {
    if (p->current_token.type == TOK_INDENT) {
        return parse_block(p);
    } else {
        return parse_expr(p);
    }
}

/**
 * @brief Rule 9: Parses function definition
 * 
 * @param p Pointer to parser
 * @param is_main True if preceded by @main
 * @return AST_FUNC_DEF node
 */
static ASTNode* parse_func_def(Parser *p, bool is_main) {
    int line = p->current_token.line;
    check_token(p, TOK_DEF, "Expected 'def'");

    if (p->current_token.type != TOK_ID) {
        parsing_error("Expected function name after 'def'", p);
    }
    char* func_name = copy_string(p->current_token.attribute.string_val);
    next_token(p);

    int list_count = 0;
    ParamList* param_lists = parse_func_params(p, &list_count);
    Type* ret_type = parse_optional_type(p);

    check_token(p, TOK_ASSIGN, "Expected '=' after function header");
    skip_optional_newline(p);
    ASTNode* body = parse_func_body(p);

    return ast_new_func_def(func_name, is_main, ret_type, list_count, param_lists, body, line);
}

/**
 * @brief Rules 42 to 44: Parses functions inside extension block
 * 
 * @param p Pointer to parser
 * @param ext_block Target AST_EXT_BLOCK node
 */
static void parse_ext_func_list(Parser *p, ASTNode* ext_block) {
    // Rule 44: End of indented block
    if (p->current_token.type == TOK_DEDENT || p->current_token.type == TOK_EOF) {
        return;
    }
    // Rule 43: Skip empty lines inside extension block
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
        parse_ext_func_list(p, ext_block);
        return;
    }
    // Rule 42: Function definition followed by next functions
    ASTNode* method = parse_func_def(p, false);
    ast_block_add(ext_block, method);
    parse_ext_func_list(p, ext_block);
}

/**
 * @brief Rules 39 and 40: Parses extension body
 * 
 * @param p Pointer to parser
 * @param ext_block Target AST_EXT_BLOCK node
 */
static void parse_ext_body(Parser *p, ASTNode* ext_block) {
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
        check_token(p, TOK_INDENT, "Expected indent before extension function definition");
        parse_ext_func_list(p, ext_block);
        check_token(p, TOK_DEDENT, "Expected dedent after extension function list");
    } else {
        ASTNode* single_method = parse_func_def(p, false);
        ast_block_add(ext_block, single_method);
    }
}

/**
 * @brief Rules 37 and 38: Parses extension definition: extension (id: type) ext_body
 * 
 * @param p Pointer to parser
 * @return AST_EXT_BLOCK node
 */
static ASTNode* parse_extension_def(Parser *p) {
    int line = p->current_token.line;
    check_token(p, TOK_EXTENSION, "Expected 'extension'");
    check_token(p, TOK_LPAREN, "Expected '(' after 'extension'");

    if (p->current_token.type != TOK_ID) {
        parsing_error("Expected receiver name after '(' in extension", p);
    }
    char* receiver_name = copy_string(p->current_token.attribute.string_val);
    next_token(p);

    check_token(p, TOK_COLON, "Expected ':' after receiver name in extension");
    Type* receiver_type = parse_type(p);
    check_token(p, TOK_RPAREN, "Expected ')' after receiver type in extension");

    ASTNode* ext_block = ast_new_ext_block(receiver_name, receiver_type, line);
    parse_ext_body(p, ext_block);
    return ext_block;
}

/**
 * @brief Rules 5 to 8: Parses top-level item (@main, def, extension, newline)
 * 
 * @param p Pointer to parser
 * @return AST_FUNC_DEF, AST_EXT_BLOCK, or NULL for empty lines
 */
static ASTNode* parse_top_item(Parser *p) {
    // Rule 8: Empty line
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
        return NULL;
    }

    // Rule 5: Entry point function marked with @main
    if (p->current_token.type == TOK_AT) {
        next_token(p);
        if (p->current_token.type == TOK_ID && strcmp(p->current_token.attribute.string_val, "main") == 0) {
            next_token(p);
        } else {
            parsing_error("Expected 'main' after '@'", p);
        }
        
        skip_optional_newline(p);
        return parse_func_def(p, true);
    }

    // Rule 6: Regular function definition starting with 'def'
    if (p->current_token.type == TOK_DEF) {
        return parse_func_def(p, false);
    }

    // Rule 7: Extension definition starting with 'extension'
    if (p->current_token.type == TOK_EXTENSION) {
        return parse_extension_def(p);
    }

    parsing_error("Unexpected token at top level. Only functions or extensions are allowed", p);
    return NULL;
}

/**
 * @brief Rules 3 and 4: Parses top-level items until EOF
 * 
 * @param p Pointer to parser
 * @param program Root AST_PROGRAM node
 */
static void parse_top_level_list(Parser *p, ASTNode* program) {
    while (p->current_token.type != TOK_EOF) {
        ASTNode* item = parse_top_item(p);
        if (item != NULL) {
            ast_block_add(program, item);
        }
    }
}

/**
 * @brief Parses lambda body (expression or indented block)
 * 
 * @param p Pointer to parser
 * @return AST_BLOCK or expression ASTNode*
 */
ASTNode* parse_lambda_body(Parser *p) {
    if (p->current_token.type == TOK_NEWLINE) {
        next_token(p);
    }
    if (p->current_token.type == TOK_INDENT) {
        return parse_block(p);
    } else {
        return parse_expr(p);
    }
}

/**
 * @brief Parses interpolated body (expression or indented block)
 * 
 * @param p Pointer to parser
 * @return AST_BLOCK or expression ASTNode*
 */
ASTNode* parse_interp_body(Parser *p) {
    int line = p->current_token.line;
    while (p->current_token.type == TOK_NEWLINE ||
           p->current_token.type == TOK_INDENT ||
           p->current_token.type == TOK_DEDENT) {
        next_token(p);
    }

    // If starting with statement keyword, parse after '}'
    if (p->current_token.type == TOK_VAL ||
        p->current_token.type == TOK_VAR ||
        p->current_token.type == TOK_IF ||
        p->current_token.type == TOK_WHILE ||
        p->current_token.type == TOK_RETURN ||
        (p->current_token.type == TOK_ID && peek_token(p).type == TOK_ASSIGN)) {
        
        ASTNode* block = ast_new_block(line);
        while (p->current_token.type != TOK_RBRACE && p->current_token.type != TOK_EOF) {
            if (p->current_token.type == TOK_NEWLINE ||
                p->current_token.type == TOK_INDENT ||
                p->current_token.type == TOK_DEDENT ||
                p->current_token.type == TOK_SEMICOLON) {
                next_token(p);
                continue;
            }
            ASTNode* stmt = parse_statement(p);
            if (stmt != NULL) {
                ast_block_add(block, stmt);
            }
        }
        return block;
    }

    // Otherwise it's a normal expression
    ASTNode* expr = parse_expr(p);
    while (p->current_token.type == TOK_NEWLINE ||
           p->current_token.type == TOK_INDENT ||
           p->current_token.type == TOK_DEDENT) {
        next_token(p);
    }
    return expr;
}

/**
 * @brief Parses lambda expression: (params) => body (callable from expr_parser.c)
 * 
 * @param p Pointer to parser
 * @return AST_LAMBDA node
 */
ASTNode* parse_lambda_expr(Parser *p) {
    int line = p->current_token.line;
    check_token(p, TOK_LPAREN, "Expected '(' for lambda expression");
    ParamList params = parse_param_list(p);
    check_token(p, TOK_RPAREN, "Expected ')' after lambda parameters");
    check_token(p, TOK_ARROW, "Expected '=>' in lambda expression");
    ASTNode* body = parse_lambda_body(p);
    return ast_new_lambda(params, body, line);
}

/**
 * @brief Main function for parser
 * 
 * @param scanner Initialized scanner instance
 * @return Root AST_PROGRAM node on success (exits with code 2 on syntax error)
 */
ASTNode* parse(Scanner *scanner) {
    Parser p;
    p.scanner = scanner;
    p.current_token.attribute.string_val = NULL;
    p.lookahead_count = 0;
    for (int i = 0; i < LOOKAHEAD_MAX; i++) {
        p.lookahead_buf[i].attribute.string_val = NULL;
    }
    next_token(&p);

    check_prologue(&p);

    ASTNode* program = ast_new_program(p.current_token.line);
    parse_top_level_list(&p, program);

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

    return program;
}