/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file ast.h
 * @brief Definition of AST (Abstract Syntax Tree) structure
 * 
 * @author Radovan Psotný (xpsotnr00)
 */

#ifndef AST_H
#define AST_H

#include <stdbool.h>
#include "symtable.h"

typedef enum {
    // Top level
    AST_PROGRAM,
    AST_FUNC_DEF,
    AST_EXT_BLOCK,
    AST_BLOCK,

    // Statements
    AST_VAR_DECL,       // val / var x [: Type] = expr
    AST_ASSIGN,
    AST_IF,
    AST_WHILE,
    AST_RETURN,

    // Expressions and calls
    AST_CALL,
    AST_METHOD_CALL,
    AST_LAMBDA,
    AST_INTERP_STR,
    AST_BIN_OP,
    AST_UNARY_OP,
    AST_IDENT,
    AST_LITERAL         // Int, Double, String, Boolean, Unit ()
} ASTNodeKind;

typedef enum {
    OP_ADD, OP_SUB, OP_MUL, OP_DIV,
    OP_EQ, OP_NEQ, OP_LT, OP_LTE, OP_GT, OP_GTE,
    OP_AND, OP_OR,
    OP_NEG, OP_NOT
} OperatorKind;

typedef struct {
    struct ASTNode**    args;
    int                 arg_count;
} ArgList;

typedef struct ASTNode {
    ASTNodeKind kind;
    int         line;

    // Semantic annotations
    Type*       inferred_type;
    Symbol*     symbol;
    bool        needs_int2float;   // for codegen: needs to be converted to Double?

    union {
        // AST_PROGRAM, AST_BLOCK, AST_EXT_BLOCK
        struct {
            struct ASTNode**    items;
            int                 count;
            int                 capacity;
            Type*               receiver_type;    // only for AST_EXT_BLOCK (EXTKW)
            char*               receiver_name;    // receiver in extension (value: Int)
        } block;

        // AST_FUNC_DEF
        struct {
            char*           name;
            bool            is_main;
            Type*           return_type; // NULL if not explicitly given
            int             list_count;
            ParamList*      param_lists;
            struct ASTNode* body;   // statement or AST_BLOCK
        } func_def;

        // AST_VAR_DECL
        struct {
            char*           name;
            bool            is_mutable;
            Type*           declared_type;    // NULL if not explicitly given
            struct ASTNode* init_expr;
        } var_decl;

        // AST_ASSIGN
        struct {
            char*           target_name;
            struct ASTNode* value_expr;
        } assign;

        // AST_IF
        struct {
            struct ASTNode* condition;
            struct ASTNode* then_branch;
            struct ASTNode* else_branch;    // Could be NULL
        } if_stmt;

        // AST_WHILE
        struct {
            struct ASTNode* condition;
            struct ASTNode* body;
        } while_stmt;

        // AST_RETURN
        struct {
            struct ASTNode* expr;   // NULL for bare 'return'
        } ret_stmt;

        // AST_CALL, AST_METHOD_CALL
        struct {
            struct ASTNode* receiver;       // NULL for basic call, expression before dot for EXTKW
            char*           callee_name;    // Name of function/variable with LAMBDA
            int             call_list_count;
            ArgList*        arg_lists;
        } call;

        // AST_LAMBDA
        struct {
            ParamList       params;
            struct ASTNode* body;   // expression or AST_BLOCK
        } lambda;

        // AST_INTERP_STR
        struct {
            struct ASTNode** parts;
            int part_count;
        } interp_str;

        // AST_BIN_OP
        struct {
            OperatorKind    op;
            struct ASTNode* left;
            struct ASTNode* right;
        } bin_op;

        // AST_UNARY_OP
        struct {
            OperatorKind    op;
            struct ASTNode* operand;
        } unary_op;

        // AST_IDENT
        struct {
            char* name;
        } ident;

        // AST_LITERAL
        struct {
            TypeKind        lit_type;  // TYPE_INT, TYPE_DOUBLE, TYPE_STRING, TYPE_BOOL, TYPE_UNIT
            union {
                long long   int_val;
                double      double_val;
                char*       str_val;
                bool        bool_val;
                void*       unit_val;
            } val;
        } literal;
    } data;
} ASTNode;

// Top level & blocks
ASTNode* ast_new_program(int line);
ASTNode* ast_new_block(int line);
ASTNode* ast_new_ext_block(char* receiver_name, Type* receiver_type, int line);
void ast_block_add(ASTNode* block, ASTNode* item);

ASTNode* ast_new_func_def(char* name, bool is_main, Type* return_type, int list_count, ParamList* param_lists, ASTNode* body, int line);

// Statements
ASTNode* ast_new_var_decl(char* name, bool is_mutable, Type* decl_type, ASTNode* init_expr, int line);
ASTNode* ast_new_assign(char* target_name, ASTNode* value_expr, int line);
ASTNode* ast_new_if(ASTNode* cond, ASTNode* then_br, ASTNode* else_br, int line);
ASTNode* ast_new_while(ASTNode* cond, ASTNode* cycle_body, int line);
ASTNode* ast_new_return(ASTNode* expr, int line);

// Expressions and calls
ASTNode* ast_new_call(char* callee_name, int line);
ASTNode* ast_new_method_call(ASTNode* receiver, char* callee_name, int line);
void ast_call_add_arglist(ASTNode* call_node, ASTNode** args, int arg_count);

ASTNode* ast_new_lambda(ParamList params, ASTNode* body, int line);
ASTNode* ast_new_interp_str(int line);
void ast_interp_add_part(ASTNode* interp_node, ASTNode* part);

ASTNode* ast_new_bin_op(OperatorKind op, ASTNode* left, ASTNode* right, int line);
ASTNode* ast_new_unary_op(OperatorKind op, ASTNode* operand, int line);
ASTNode* ast_new_ident(char* name, int line);

// Literals
ASTNode* ast_new_literal_int(long long val, int line);
ASTNode* ast_new_literal_double(double val, int line);
ASTNode* ast_new_literal_string(char* val, int line);
ASTNode* ast_new_literal_boolean(bool val, int line);
ASTNode* ast_new_literal_unit(int line);

void ast_free(ASTNode* node);
void ast_print(const ASTNode* node, int indent);

#endif