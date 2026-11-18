/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file ast.c
 * @brief Functions above AST structure
 * 
 * @author Radovan Psotný (xpsotnr00)
 */

#include "ast.h"
#include "utils.h"
#include <stdio.h>
#include <string.h>

static ASTNode* ast_new_node(ASTNodeKind kind, int line) {
    ASTNode* node = (ASTNode*)xmalloc(sizeof(ASTNode));
    memset(node, 0, sizeof(ASTNode));
    node->kind = kind;
    node->line = line;
    return node;
}

static void ast_type_free(Type* type) {
    if (type == NULL) {
        return;
    }
    if (type->kind == TYPE_FUNC) {
        if (type->param_types != NULL) {
            for (int i = 0; i < type->param_count; i++) {
                ast_type_free(type->param_types[i]);
            }
            xfree(type->param_types);
        }
        ast_type_free(type->return_type);
    }
    xfree(type);
}

static void ast_param_list_free(ParamList* list) {
    if (list == NULL) {
        return;
    }
    for (int i = 0; i < list->param_count; i++) {
        if (list->param_types != NULL) {
            ast_type_free(list->param_types[i]);
        }
        if (list->param_names != NULL) {
            xfree(list->param_names[i]);
        }
    }
    xfree(list->param_types);
    xfree(list->param_names);
    xfree(list->param_symbols);
}

static void print_indent(int indent) {
    for (int i = 0; i < indent; i++) {
        printf("  ");
    }
}

// Top level and blocks
ASTNode* ast_new_program(int line) {
    return ast_new_node(AST_PROGRAM, line);
}

ASTNode* ast_new_block(int line) {
    return ast_new_node(AST_BLOCK, line);
}

ASTNode* ast_new_ext_block(char* receiver_name, Type* receiver_type, int line) {
    ASTNode* node = ast_new_node(AST_EXT_BLOCK, line);
    node->data.block.receiver_name = receiver_name;
    node->data.block.receiver_type = receiver_type;
    return node;
}

void ast_block_add(ASTNode* block, ASTNode* item) {
    if (block == NULL || item == NULL) {
        return;
    }
    if (block->data.block.count >= block->data.block.capacity) {
        int new_cap = (block->data.block.capacity == 0) ? 8 : block->data.block.capacity * 2;
        block->data.block.items = (ASTNode**)xrealloc(block->data.block.items, sizeof(ASTNode*) * new_cap);
        block->data.block.capacity = new_cap;
    }
    block->data.block.items[block->data.block.count++] = item;
}

ASTNode* ast_new_func_def(char* name, bool is_main, Type* return_type, int list_count, ParamList* param_lists, ASTNode* body, int line) {
    ASTNode* node = ast_new_node(AST_FUNC_DEF, line);
    node->data.func_def.name = name;
    node->data.func_def.is_main = is_main;
    node->data.func_def.return_type = return_type;
    node->data.func_def.list_count = list_count;
    node->data.func_def.param_lists = param_lists;
    node->data.func_def.body = body;
    return node;
}

// Statements
ASTNode* ast_new_var_decl(char* name, bool is_mutable, Type* decl_type, ASTNode* init_expr, int line) {
    ASTNode* node = ast_new_node(AST_VAR_DECL, line);
    node->data.var_decl.name = name;
    node->data.var_decl.is_mutable = is_mutable;
    node->data.var_decl.declared_type = decl_type;
    node->data.var_decl.init_expr = init_expr;
    return node;
}

ASTNode* ast_new_assign(char* target_name, ASTNode* value_expr, int line) {
    ASTNode* node = ast_new_node(AST_ASSIGN, line);
    node->data.assign.target_name = target_name;
    node->data.assign.value_expr = value_expr;
    return node;
}

ASTNode* ast_new_if(ASTNode* cond, ASTNode* then_br, ASTNode* else_br, int line) {
    ASTNode* node = ast_new_node(AST_IF, line);
    node->data.if_stmt.condition = cond;
    node->data.if_stmt.then_branch = then_br;
    node->data.if_stmt.else_branch = else_br;
    return node;
}

ASTNode* ast_new_while(ASTNode* cond, ASTNode* cycle_body, int line) {
    ASTNode* node = ast_new_node(AST_WHILE, line);
    node->data.while_stmt.condition = cond;
    node->data.while_stmt.body = cycle_body;
    return node;
}

ASTNode* ast_new_return(ASTNode* expr, int line) {
    ASTNode* node = ast_new_node(AST_RETURN, line);
    node->data.ret_stmt.expr = expr;
    return node;
}

// Expressions & calls
ASTNode* ast_new_call(char* callee_name, int line) {
    ASTNode* node = ast_new_node(AST_CALL, line);
    node->data.call.receiver = NULL;
    node->data.call.callee_name = callee_name;
    return node;
}

ASTNode* ast_new_method_call(ASTNode* receiver, char* callee_name, int line) {
    ASTNode* node = ast_new_node(AST_METHOD_CALL, line);
    node->data.call.receiver = receiver;
    node->data.call.callee_name = callee_name;
    return node;
}

void ast_call_add_arglist(ASTNode* call_node, ASTNode** args, int arg_count) {
    if (call_node == NULL) {
        return;
    }
    int idx = call_node->data.call.call_list_count;
    call_node->data.call.arg_lists = (ArgList*)xrealloc(
        call_node->data.call.arg_lists,
        sizeof(ArgList) * (idx + 1)
    );
    call_node->data.call.arg_lists[idx].args = args;
    call_node->data.call.arg_lists[idx].arg_count = arg_count;
    call_node->data.call.call_list_count++;
}

ASTNode* ast_new_lambda(ParamList params, ASTNode* body, int line) {
    ASTNode* node = ast_new_node(AST_LAMBDA, line);
    node->data.lambda.params = params;
    node->data.lambda.body = body;
    return node;
}

ASTNode* ast_new_interp_str(int line) {
    return ast_new_node(AST_INTERP_STR, line);
}

void ast_interp_add_part(ASTNode* interp_node, ASTNode* part) {
    if (interp_node == NULL || part == NULL) {
        return;
    }
    int idx = interp_node->data.interp_str.part_count;
    interp_node->data.interp_str.parts = (ASTNode**)xrealloc(
        interp_node->data.interp_str.parts,
        sizeof(ASTNode*) * (idx + 1)
    );
    interp_node->data.interp_str.parts[idx] = part;
    interp_node->data.interp_str.part_count++;
}

ASTNode* ast_new_bin_op(OperatorKind op, ASTNode* left, ASTNode* right, int line) {
    ASTNode* node = ast_new_node(AST_BIN_OP, line);
    node->data.bin_op.op = op;
    node->data.bin_op.left = left;
    node->data.bin_op.right = right;
    return node;
}

ASTNode* ast_new_unary_op(OperatorKind op, ASTNode* operand, int line) {
    ASTNode* node = ast_new_node(AST_UNARY_OP, line);
    node->data.unary_op.op = op;
    node->data.unary_op.operand = operand;
    return node;
}

ASTNode* ast_new_ident(char* name, int line) {
    ASTNode* node = ast_new_node(AST_IDENT, line);
    node->data.ident.name = name;
    return node;
}

// Literals
ASTNode* ast_new_literal_int(long long val, int line) {
    ASTNode* node = ast_new_node(AST_LITERAL, line);
    node->data.literal.lit_type = TYPE_INT;
    node->data.literal.val.int_val = val;
    return node;
}

ASTNode* ast_new_literal_double(double val, int line) {
    ASTNode* node = ast_new_node(AST_LITERAL, line);
    node->data.literal.lit_type = TYPE_DOUBLE;
    node->data.literal.val.double_val = val;
    return node;
}

ASTNode* ast_new_literal_string(char* val, int line) {
    ASTNode* node = ast_new_node(AST_LITERAL, line);
    node->data.literal.lit_type = TYPE_STRING;
    node->data.literal.val.str_val = val;
    return node;
}

ASTNode* ast_new_literal_boolean(bool val, int line) {
    ASTNode* node = ast_new_node(AST_LITERAL, line);
    node->data.literal.lit_type = TYPE_BOOL;
    node->data.literal.val.bool_val = val;
    return node;
}

ASTNode* ast_new_literal_unit(int line) {
    ASTNode* node = ast_new_node(AST_LITERAL, line);
    node->data.literal.lit_type = TYPE_UNIT;
    node->data.literal.val.unit_val = NULL;
    return node;
}

void ast_free(ASTNode* node) {
    if (node == NULL) {
        return;
    }

    // node->symbol is owned by symtable, so it is not freed here
    switch (node->kind) {
        case AST_PROGRAM:
        case AST_BLOCK:
        case AST_EXT_BLOCK:
            for (int i = 0; i < node->data.block.count; i++) {
                ast_free(node->data.block.items[i]);
            }
            xfree(node->data.block.items);
            xfree(node->data.block.receiver_name);
            ast_type_free(node->data.block.receiver_type);
            break;

        case AST_FUNC_DEF:
            xfree(node->data.func_def.name);
            ast_type_free(node->data.func_def.return_type);
            if (node->data.func_def.param_lists != NULL) {
                for (int i = 0; i < node->data.func_def.list_count; i++) {
                    ast_param_list_free(&node->data.func_def.param_lists[i]);
                }
                xfree(node->data.func_def.param_lists);
            }
            ast_free(node->data.func_def.body);
            break;

        case AST_VAR_DECL:
            xfree(node->data.var_decl.name);
            ast_type_free(node->data.var_decl.declared_type);
            ast_free(node->data.var_decl.init_expr);
            break;

        case AST_ASSIGN:
            xfree(node->data.assign.target_name);
            ast_free(node->data.assign.value_expr);
            break;

        case AST_IF:
            ast_free(node->data.if_stmt.condition);
            ast_free(node->data.if_stmt.then_branch);
            ast_free(node->data.if_stmt.else_branch);
            break;

        case AST_WHILE:
            ast_free(node->data.while_stmt.condition);
            ast_free(node->data.while_stmt.body);
            break;

        case AST_RETURN:
            ast_free(node->data.ret_stmt.expr);
            break;

        case AST_CALL:
        case AST_METHOD_CALL:
            ast_free(node->data.call.receiver);
            xfree(node->data.call.callee_name);
            if (node->data.call.arg_lists != NULL) {
                for (int i = 0; i < node->data.call.call_list_count; i++) {
                    for (int j = 0; j < node->data.call.arg_lists[i].arg_count; j++) {
                        ast_free(node->data.call.arg_lists[i].args[j]);
                    }
                    xfree(node->data.call.arg_lists[i].args);
                }
                xfree(node->data.call.arg_lists);
            }
            break;

        case AST_LAMBDA:
            ast_param_list_free(&node->data.lambda.params);
            ast_free(node->data.lambda.body);
            break;

        case AST_INTERP_STR:
            if (node->data.interp_str.parts != NULL) {
                for (int i = 0; i < node->data.interp_str.part_count; i++) {
                    ast_free(node->data.interp_str.parts[i]);
                }
                xfree(node->data.interp_str.parts);
            }
            break;

        case AST_BIN_OP:
            ast_free(node->data.bin_op.left);
            ast_free(node->data.bin_op.right);
            break;

        case AST_UNARY_OP:
            ast_free(node->data.unary_op.operand);
            break;

        case AST_IDENT:
            xfree(node->data.ident.name);
            break;

        case AST_LITERAL:
            if (node->data.literal.lit_type == TYPE_STRING) {
                xfree(node->data.literal.val.str_val);
            }
            break;
    }

    ast_type_free(node->inferred_type);
    xfree(node);
}


// Purely debugging code to visualise constructed AST
void ast_print(const ASTNode* node, int indent) {
    if (node == NULL) {
        return;
    }
    print_indent(indent);

    switch (node->kind) {
        case AST_PROGRAM:
            printf("PROGRAM (%d items)\n", node->data.block.count);
            for (int i = 0; i < node->data.block.count; i++) ast_print(node->data.block.items[i], indent + 1);
            break;
        case AST_BLOCK:
            printf("BLOCK (%d stmts)\n", node->data.block.count);
            for (int i = 0; i < node->data.block.count; i++) ast_print(node->data.block.items[i], indent + 1);
            break;
        case AST_EXT_BLOCK:
            printf("EXT_BLOCK (receiver: %s)\n", node->data.block.receiver_name);
            for (int i = 0; i < node->data.block.count; i++) ast_print(node->data.block.items[i], indent + 1);
            break;
        case AST_FUNC_DEF:
            printf("FUNC_DEF %s%s (lists: %d)\n", node->data.func_def.is_main ? "@main " : "", node->data.func_def.name, node->data.func_def.list_count);
            ast_print(node->data.func_def.body, indent + 1);
            break;
        case AST_VAR_DECL:
            printf("VAR_DECL %s %s\n", node->data.var_decl.is_mutable ? "var" : "val", node->data.var_decl.name);
            ast_print(node->data.var_decl.init_expr, indent + 1);
            break;
        case AST_ASSIGN:
            printf("ASSIGN %s\n", node->data.assign.target_name);
            ast_print(node->data.assign.value_expr, indent + 1);
            break;
        case AST_IF:
            printf("IF\n");
            ast_print(node->data.if_stmt.condition, indent + 1);
            ast_print(node->data.if_stmt.then_branch, indent + 1);
            if (node->data.if_stmt.else_branch) ast_print(node->data.if_stmt.else_branch, indent + 1);
            break;
        case AST_WHILE:
            printf("WHILE\n");
            ast_print(node->data.while_stmt.condition, indent + 1);
            ast_print(node->data.while_stmt.body, indent + 1);
            break;
        case AST_RETURN:
            printf("RETURN\n");
            if (node->data.ret_stmt.expr) ast_print(node->data.ret_stmt.expr, indent + 1);
            break;
        case AST_CALL:
        case AST_METHOD_CALL:
            printf("%s %s (arg_lists: %d)\n", node->kind == AST_CALL ? "CALL" : "METHOD_CALL", node->data.call.callee_name, node->data.call.call_list_count);
            if (node->data.call.receiver) ast_print(node->data.call.receiver, indent + 1);
            for (int i = 0; i < node->data.call.call_list_count; i++) {
                for (int j = 0; j < node->data.call.arg_lists[i].arg_count; j++) {
                    ast_print(node->data.call.arg_lists[i].args[j], indent + 1);
                }
            }
            break;
        case AST_LAMBDA:
            printf("LAMBDA (params: %d)\n", node->data.lambda.params.param_count);
            ast_print(node->data.lambda.body, indent + 1);
            break;
        case AST_INTERP_STR:
            printf("INTERP_STR (%d parts)\n", node->data.interp_str.part_count);
            for (int i = 0; i < node->data.interp_str.part_count; i++) ast_print(node->data.interp_str.parts[i], indent + 1);
            break;
        case AST_BIN_OP:
            printf("BIN_OP (op: %d)\n", node->data.bin_op.op);
            ast_print(node->data.bin_op.left, indent + 1);
            ast_print(node->data.bin_op.right, indent + 1);
            break;
        case AST_UNARY_OP:
            printf("UNARY_OP (op: %d)\n", node->data.unary_op.op);
            ast_print(node->data.unary_op.operand, indent + 1);
            break;
        case AST_IDENT:
            printf("IDENT %s\n", node->data.ident.name);
            break;
        case AST_LITERAL:
            if (node->data.literal.lit_type == TYPE_INT) printf("LIT_INT %lld\n", node->data.literal.val.int_val);
            else if (node->data.literal.lit_type == TYPE_DOUBLE) printf("LIT_DOUBLE %g\n", node->data.literal.val.double_val);
            else if (node->data.literal.lit_type == TYPE_STRING) printf("LIT_STR \"%s\"\n", node->data.literal.val.str_val);
            else if (node->data.literal.lit_type == TYPE_BOOL) printf("LIT_BOOL %s\n", node->data.literal.val.bool_val ? "true" : "false");
            else printf("LIT_UNIT ()\n");
            break;
    }
}