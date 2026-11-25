/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file semantic.c
 * @brief Implementation of the semantic analyzer
 *
 * @author Radovan Psotny (xpsotnr00), Jakub Glezl (xglezlj00)
 */

#include "semantic.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "symtable.h"
#include "utils.h"

static ASTNode* g_ast_root = NULL;
static Scope* g_popped_scopes = NULL;

static void decorate_func_def(SemanticContext* semantic_context, ASTNode* node,
                              ScopeStack* scope_stack,
                              const char* receiver_name);

static void semantic_error(int line, int error_code, const char* format, ...) {
  fprintf(stderr, "Semantic error (Line %d): ", line);
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fprintf(stderr, "\n");

  exit(error_code);
}

static Type* create_primitive_type(TypeKind kind) {
  Type* type = xmalloc(sizeof(Type));
  type->kind = kind;
  type->param_count = 0;
  type->param_types = NULL;
  type->return_type = NULL;
  return type;
}

static void register_builtin(ScopeStack* scope_stack, const char* name,
                             TypeKind ret, int param_count,
                             const TypeKind* params) {
  ParamList* param_lists = xmalloc(sizeof(ParamList) * 1);
  param_lists[0].param_count = param_count;
  if (param_count > 0) {
    Type** param_types = xmalloc(sizeof(Type*) * param_count);

    for (int i = 0; i < param_count; i++) {
      param_types[i] = create_primitive_type(params[i]);
    }
    param_lists[0].param_types = param_types;
  } else {
    param_lists[0].param_types = NULL;
  }
  param_lists[0].param_names = NULL;
  param_lists[0].param_symbols = NULL;

  FunctionInfo* function_info = xmalloc(sizeof(FunctionInfo));
  function_info->return_type = create_primitive_type(ret);
  function_info->has_explicit_return_type = true;
  function_info->is_main = false;
  function_info->list_count = 1;
  function_info->param_lists = param_lists;
  function_info->codegen_label = NULL;
  function_info->receiver_symbol = NULL;

  Symbol* symbol = xmalloc(sizeof(Symbol));
  symbol->entry_type = FUNCTION;
  symbol->type = NULL;
  symbol->is_declared = true;
  symbol->is_mutable = false;
  symbol->codegen_name = NULL;
  symbol->function_info = function_info;
  symbol->receiver_type = NULL;

  char* key = xmalloc(strlen(name) + 1);
  strcpy(key, name);
  scope_insert(scope_stack, symbol, key, 0);
}

static void push_builtins(ScopeStack* scope_stack) {
  // print()
  register_builtin(scope_stack, "print", TYPE_UNIT, 1, (TypeKind[]){TYPE_ANY});

  // readLine();
  register_builtin(scope_stack, "readLine", TYPE_STRING, 0, NULL);

  // readInt();
  register_builtin(scope_stack, "readInt", TYPE_INT, 0, NULL);

  // readDouble();
  register_builtin(scope_stack, "readDouble", TYPE_DOUBLE, 0, NULL);

  // readBoolean();
  register_builtin(scope_stack, "readBoolean", TYPE_BOOL, 0, NULL);

  // toStr();
  register_builtin(scope_stack, "toStr", TYPE_STRING, 1,
                   (TypeKind[]){TYPE_ANY});

  // toInt();
  register_builtin(scope_stack, "toInt", TYPE_INT, 1,
                   (TypeKind[]){TYPE_DOUBLE});

  // strLength();
  register_builtin(scope_stack, "strLength", TYPE_INT, 1,
                   (TypeKind[]){TYPE_STRING});

  // subStr();
  register_builtin(scope_stack, "subStr", TYPE_STRING, 3,
                   (TypeKind[]){TYPE_STRING, TYPE_INT, TYPE_INT});

  // ord();
  register_builtin(scope_stack, "ord", TYPE_INT, 2,
                   (TypeKind[]){TYPE_STRING, TYPE_INT});

  // chr();
  register_builtin(scope_stack, "chr", TYPE_STRING, 1, (TypeKind[]){TYPE_INT});
}

static Type* clone_type(const Type* src) {
  if (src == NULL) {
    return NULL;
  }

  Type* copy = xmalloc(sizeof(Type));
  copy->kind = src->kind;
  copy->param_count = src->param_count;
  copy->param_types = NULL;
  copy->return_type = NULL;

  // LAMBDAS - recursive copy of param types and return type
  if (src->param_count > 0 && src->param_types != NULL) {
    copy->param_types = xmalloc(sizeof(Type*) * src->param_count);
    for (int i = 0; i < src->param_count; i++) {
      copy->param_types[i] = clone_type(src->param_types[i]);
    }
  }

  if (src->return_type != NULL) {
    copy->return_type = clone_type(src->return_type);
  }

  return copy;
}

static ParamList* clone_param_lists(const ParamList* src, int list_count) {
  if (list_count <= 0 || src == NULL) {
    return NULL;
  }

  ParamList* copy = xmalloc(sizeof(ParamList) * list_count);

  for (int i = 0; i < list_count; i++) {
    int count = src[i].param_count;
    copy[i].param_count = count;

    if (count > 0) {
      copy[i].param_types = xmalloc(sizeof(Type*) * count);
      copy[i].param_names = xmalloc(sizeof(char*) * count);
      copy[i].param_symbols = xmalloc(sizeof(Symbol*) * count);

      for (int j = 0; j < count; j++) {
        copy[i].param_types[j] = clone_type(src[i].param_types[j]);

        const char* pname = src[i].param_names[j];
        copy[i].param_names[j] = xmalloc(strlen(pname) + 1);
        strcpy(copy[i].param_names[j], pname);
        copy[i].param_symbols[j] = NULL;
      }
    } else {
      copy[i].param_types = NULL;
      copy[i].param_names = NULL;
      copy[i].param_symbols = NULL;
    }
  }

  return copy;
}

// Helper to recursively build a unique string representation for function types
static void append_type_str(const Type* type, char* buf, size_t size,
                            size_t* pos) {
  if (type == NULL) {
    return;
  }
  switch (type->kind) {
    case TYPE_INT:
      *pos += snprintf(buf + *pos, size - *pos, "Int");
      break;
    case TYPE_DOUBLE:
      *pos += snprintf(buf + *pos, size - *pos, "Double");
      break;
    case TYPE_STRING:
      *pos += snprintf(buf + *pos, size - *pos, "String");
      break;
    case TYPE_UNIT:
      *pos += snprintf(buf + *pos, size - *pos, "Unit");
      break;
    case TYPE_BOOL:
      *pos += snprintf(buf + *pos, size - *pos, "Boolean");
      break;
    case TYPE_ANY:
      *pos += snprintf(buf + *pos, size - *pos, "Any");
      break;
    case TYPE_FUNC:
      *pos += snprintf(buf + *pos, size - *pos, "Func_%d", type->param_count);
      for (int i = 0; i < type->param_count; i++) {
        *pos += snprintf(buf + *pos, size - *pos, "_");
        append_type_str(type->param_types[i], buf, size, pos);
      }
      *pos += snprintf(buf + *pos, size - *pos, "_to_");
      append_type_str(type->return_type, buf, size, pos);
      break;
    default:
      break;
  }
}

static char* type_to_string(const Type* type) {
  if (type == NULL) {
    return NULL;
  }
  switch (type->kind) {
    case TYPE_INT:
      return "Int";
    case TYPE_DOUBLE:
      return "Double";
    case TYPE_STRING:
      return "String";
    case TYPE_UNIT:
      return "Unit";
    case TYPE_BOOL:
      return "Boolean";
    case TYPE_ANY:
      return "Any";
    case TYPE_FUNC: {
      // Build full signature string so extension methods on different function
      // types do not collide
      static char func_buf[512];
      size_t pos = 0;
      func_buf[0] = '\0';
      append_type_str(type, func_buf, sizeof(func_buf), &pos);
      return func_buf;
    }
    default:
      return NULL;
  }
}

static char* generate_var_name(ScopeStack* scope_stack, const char* name) {
  int id = scope_stack->variable_counter++;
  int counter_len = snprintf(NULL, 0, "%s$%d", name, id);

  char* codegen_name = xmalloc(counter_len + 1);
  snprintf(codegen_name, counter_len + 1, "%s$%d", name, id);

  return codegen_name;
}

static void register_function(ScopeStack* scope_stack, ASTNode* func_node,
                              const char* key_name, const Type* receiver_type) {
  FunctionInfo* info = xmalloc(sizeof(FunctionInfo));

  if (func_node->data.func_def.return_type != NULL) {
    info->return_type = clone_type(func_node->data.func_def.return_type);
    info->has_explicit_return_type = true;
  } else {
    info->return_type = create_primitive_type(TYPE_UNINFERRED);
    info->has_explicit_return_type = false;
  }

  info->is_main = func_node->data.func_def.is_main;
  info->list_count = func_node->data.func_def.list_count;
  info->param_lists =
      clone_param_lists(func_node->data.func_def.param_lists, info->list_count);
  info->codegen_label = NULL;
  info->receiver_symbol = NULL;

  // Pack the data into Symbol structure
  Symbol* symbol = xmalloc(sizeof(Symbol));
  symbol->entry_type = FUNCTION;
  symbol->type = NULL;
  symbol->is_declared = true;
  symbol->is_mutable = false;
  symbol->codegen_name = NULL;
  symbol->function_info = info;
  symbol->receiver_type =
      clone_type(receiver_type);  // Only relevant for extension

  func_node->symbol = symbol;

  if (receiver_type != NULL) {
    const char* type_string = type_to_string(receiver_type);

    char* key = xmalloc(strlen(type_string) + 1 + strlen(key_name) +
                        1);  // Int#multiply
    sprintf(key, "%s#%s", type_string, key_name);
    scope_insert(scope_stack, symbol, key, func_node->line);
  } else {
    char* key = xmalloc(strlen(key_name) + 1);
    strcpy(key, key_name);
    scope_insert(scope_stack, symbol, key, func_node->line);
  }
}

static Symbol* register_param(ScopeStack* scope_stack, const char* name,
                              const Type* type, int line) {
  Symbol* param = xmalloc(sizeof(Symbol));
  param->type = clone_type(type);
  param->entry_type = VAL;
  param->is_declared = true;
  param->is_mutable = false;
  param->codegen_name = generate_var_name(scope_stack, name);
  param->function_info = NULL;
  param->receiver_type = NULL;

  char* key = xmalloc(strlen(name) + 1);
  strcpy(key, name);
  scope_insert(scope_stack, param, key, line);

  return param;
}

// Checks recursively whether all execution branches of a statement end with
// 'return'
static bool stmt_always_returns(ASTNode* stmt) {
  if (stmt == NULL) {
    return false;
  }
  if (stmt->kind == AST_RETURN) {
    return true;
  }
  if (stmt->kind == AST_BLOCK) {
    if (stmt->data.block.count == 0) {
      return false;
    }
    return stmt_always_returns(
        stmt->data.block.items[stmt->data.block.count - 1]);
  }
  if (stmt->kind == AST_IF) {
    if (stmt->data.if_stmt.else_branch == NULL) {
      return false;
    }
    return stmt_always_returns(stmt->data.if_stmt.then_branch) &&
           stmt_always_returns(stmt->data.if_stmt.else_branch);
  }
  return false;
}

// Checks recursively whether all branches of an 'if' statement yield Unit
static bool stmt_branches_yield_unit(ASTNode* stmt) {
  if (stmt == NULL) {
    return true;  // Missing else behaves as () of type Unit
  }
  if (stmt->kind == AST_IF) {
    return stmt_branches_yield_unit(stmt->data.if_stmt.then_branch) &&
           stmt_branches_yield_unit(stmt->data.if_stmt.else_branch);
  }
  if (stmt->kind == AST_BLOCK) {
    if (stmt->data.block.count == 0) {
      return true;
    }
    return stmt_branches_yield_unit(
        stmt->data.block.items[stmt->data.block.count - 1]);
  }
  if (stmt->inferred_type == NULL) {
    return true;
  }
  return stmt->inferred_type->kind == TYPE_UNIT;
}

static void process_func_def(SemanticContext* semantic_context, ASTNode* node,
                             ScopeStack* scope_stack) {
  if (node->data.func_def.is_main) {
    semantic_context->main_count++;

    if (node->data.func_def.list_count != 1 ||
        node->data.func_def.param_lists[0].param_count > 0) {
      semantic_error(node->line, ERR_SEM_CALL,
                     "main function can have only one list of parameters, "
                     "which needs to be empty");
    }

    if (node->data.func_def.return_type != NULL &&
        node->data.func_def.return_type->kind != TYPE_UNIT) {
      semantic_error(node->line, ERR_SEM_TYPE,
                     "main function needs to have return type of Unit");
    }
  } else {
    int param_lists_count = node->data.func_def.list_count;

    for (int i = 0; i < param_lists_count; i++) {
      const ParamList* param_list = &node->data.func_def.param_lists[i];
      int params_count = param_list->param_count;

      for (int j = 0; j < params_count; j++) {
        // Iterate through every parameter in previous list and compare
        for (int k = 0; k <= i; k++) {
          ParamList* compared_list = &node->data.func_def.param_lists[k];
          // If we are on current param list, check only until index j
          int compared_count = k == i ? j : compared_list->param_count;

          for (int l = 0; l < compared_count; l++) {
            if (strcmp(param_list->param_names[j],
                       compared_list->param_names[l]) == 0) {
              semantic_error(node->line, ERR_SEM_REDEFINITION,
                             "duplicate name for parameter of function %s",
                             node->data.func_def.name);
            }
          }
        }
      }
    }
  }

  if (semantic_context->main_count > 1) {
    semantic_error(node->line, ERR_SEM_REDEFINITION,
                   "multiple functions annotated as main");
  }

  register_function(scope_stack, node, node->data.func_def.name, NULL);
}

static void process_ext_block(ASTNode** nodes, int nodes_count,
                              const Type* receiver_type,
                              const char* receiver_name,
                              ScopeStack* scope_stack) {
  for (int i = 0; i < nodes_count; i++) {
    if (nodes[i]->data.func_def.is_main) {
      semantic_error(nodes[i]->line, ERR_SEM_OTHER,
                     "main is not allowed to be inside of block");
    }

    int param_lists_count = nodes[i]->data.func_def.list_count;

    for (int j = 0; j < param_lists_count; j++) {
      const ParamList* param_list = &nodes[i]->data.func_def.param_lists[j];
      int params_count = param_list->param_count;

      for (int k = 0; k < params_count; k++) {
        if (strcmp(param_list->param_names[k], receiver_name) == 0) {
          semantic_error(nodes[i]->line, ERR_SEM_REDEFINITION,
                         "parameter of extension method cannot have the same "
                         "name as the receiver name");
        }
        // Iterate through every parameter in previous list and compare
        for (int l = 0; l <= j; l++) {
          ParamList* compared_list = &nodes[i]->data.func_def.param_lists[l];
          // If we are on current param list, check only until index j
          int compared_count = l == j ? k : compared_list->param_count;

          for (int m = 0; m < compared_count; m++) {
            if (strcmp(param_list->param_names[k],
                       compared_list->param_names[m]) == 0) {
              semantic_error(nodes[i]->line, ERR_SEM_REDEFINITION,
                             "duplicate name for %d. parameter of method %s",
                             k + 1, nodes[i]->data.func_def.name);
            }
          }
        }
      }
    }

    register_function(scope_stack, nodes[i], nodes[i]->data.func_def.name,
                      receiver_type);
  }
}

static bool is_numeric(TypeKind kind) {
  return kind == TYPE_INT || kind == TYPE_DOUBLE;
}

static bool are_types_equal(const Type* a, const Type* b) {
  if (a == NULL || b == NULL) {
    return a == b;
  }
  if (a->kind != b->kind) {
    return false;
  }
  if (a->kind == TYPE_FUNC) {
    if (a->param_count != b->param_count) {
      return false;
    }
    for (int i = 0; i < a->param_count; i++) {
      if (!are_types_equal(a->param_types[i], b->param_types[i])) {
        return false;
      }
    }
    return are_types_equal(a->return_type, b->return_type);
  }
  return true;
}

static void check_argument_type(const Type* expected, ASTNode* argument,
                                const Type* actual, int line) {
  // Bulitin functions print() and toStr() accepts TYPE_ANY
  if (expected->kind == TYPE_ANY) {
    // Check if argument isn't function
    if (actual->kind == TYPE_FUNC) {
      semantic_error(line, ERR_SEM_CALL,
                     "incompatible argument type in function call");
    }
    return;
  }

  // Implicit conversion Int -> Double on function call
  if (expected->kind == TYPE_DOUBLE && actual->kind == TYPE_INT) {
    argument->needs_int2float = true;
    return;
  }

  if (!are_types_equal(expected, actual)) {
    semantic_error(line, ERR_SEM_CALL,
                   "incompatible argument type in function call");
  }
}

// Infers return type of a forward-called function on demand, or throws error 6
// if recursive
static void infer_function_on_demand(SemanticContext* semantic_context,
                                     const Symbol* sym, int call_line) {
  const FunctionInfo* info = sym->function_info;
  if (info->return_type->kind != TYPE_UNINFERRED) {
    return;
  }

  // If codegen_label is already set while return_type is still TYPE_UNINFERRED,
  // the function is currently being analyzed on the call stack (direct or
  // mutual recursion)
  if (info->codegen_label != NULL || g_ast_root == NULL) {
    semantic_error(call_line, ERR_SEM_TYPE,
                   "function called before its return type could be inferred");
  }

  ASTNode* target_node = NULL;
  const char* target_recv_name = NULL;

  for (int i = 0; i < g_ast_root->data.block.count && target_node == NULL;
       i++) {
    ASTNode* item = g_ast_root->data.block.items[i];
    if (item->kind == AST_FUNC_DEF && item->symbol == sym) {
      target_node = item;
    } else if (item->kind == AST_EXT_BLOCK) {
      for (int j = 0; j < item->data.block.count; j++) {
        if (item->data.block.items[j]->symbol == sym) {
          target_node = item->data.block.items[j];
          target_recv_name = item->data.block.receiver_name;
          break;
        }
      }
    }
  }

  if (target_node == NULL) {
    semantic_error(call_line, ERR_SEM_TYPE,
                   "function called before its return type could be inferred");
  }

  // Save current context, decorate target function, and restore context
  FunctionInfo* prev_func = semantic_context->current_function;
  bool prev_lambda = semantic_context->in_lambda;
  Scope* prev_top = semantic_context->scope_stack->stack_top;

  semantic_context->in_lambda = false;
  semantic_context->scope_stack->stack_top =
      semantic_context->scope_stack->global;

  decorate_func_def(semantic_context, target_node,
                    semantic_context->scope_stack, target_recv_name);

  semantic_context->current_function = prev_func;
  semantic_context->in_lambda = prev_lambda;
  semantic_context->scope_stack->stack_top = prev_top;
}

static void analyze_stmt(SemanticContext* semantic_context, ASTNode* statement,
                         ScopeStack* scope_stack);

static Type* analyze_expr(SemanticContext* semantic_context,
                          ASTNode* expression) {
  if (expression == NULL) {
    return NULL;
  }

  switch (expression->kind) {
    case AST_LITERAL: {
      expression->inferred_type =
          create_primitive_type(expression->data.literal.lit_type);
      return expression->inferred_type;
    }

    case AST_IDENT: {
      Symbol* sym = scope_lookup(semantic_context->scope_stack,
                                 expression->data.ident.name, expression->line);
      expression->symbol = sym;

      if (sym->entry_type == FUNCTION) {
        FunctionInfo* info = sym->function_info;

        if (info->return_type->kind == TYPE_UNINFERRED) {
          infer_function_on_demand(semantic_context, sym, expression->line);
        }

        if (info->list_count == 0) {
          expression->inferred_type = clone_type(info->return_type);
          return expression->inferred_type;
        }

        if (info->list_count == 1) {
          Type* fn_type = create_primitive_type(TYPE_FUNC);
          int pcount = info->param_lists[0].param_count;
          fn_type->param_count = pcount;
          if (pcount > 0) {
            fn_type->param_types = xmalloc(sizeof(Type*) * pcount);
            for (int i = 0; i < pcount; i++) {
              fn_type->param_types[i] =
                  clone_type(info->param_lists[0].param_types[i]);
            }
          }
          fn_type->return_type = clone_type(info->return_type);
          expression->inferred_type = fn_type;
          return expression->inferred_type;
        }

        semantic_error(
            expression->line, ERR_SEM_TYPE,
            "curried function %s cannot be used as a value without calling it",
            expression->data.ident.name);
      }

      expression->inferred_type = clone_type(sym->type);
      return expression->inferred_type;
    }

    case AST_UNARY_OP: {
      const Type* op_type =
          analyze_expr(semantic_context, expression->data.unary_op.operand);
      if (expression->data.unary_op.op == OP_NEG) {
        if (!is_numeric(op_type->kind)) {
          semantic_error(expression->line, ERR_SEM_TYPE,
                         "unary minus requires Int or Double");
        }
        expression->inferred_type = create_primitive_type(op_type->kind);
      } else if (expression->data.unary_op.op == OP_NOT) {
        if (op_type->kind != TYPE_BOOL) {
          semantic_error(expression->line, ERR_SEM_TYPE,
                         "logical NOT requires Boolean");
        }
        expression->inferred_type = create_primitive_type(TYPE_BOOL);
      }
      return expression->inferred_type;
    }

    case AST_BIN_OP: {
      ASTNode* left_node = expression->data.bin_op.left;
      ASTNode* right_node = expression->data.bin_op.right;
      const Type* l = analyze_expr(semantic_context, left_node);
      const Type* r = analyze_expr(semantic_context, right_node);
      OperatorKind op = expression->data.bin_op.op;

      // String concatenation
      if (op == OP_ADD && l->kind == TYPE_STRING && r->kind == TYPE_STRING) {
        expression->inferred_type = create_primitive_type(TYPE_STRING);
        return expression->inferred_type;
      }

      // Arithmetic operators (+, -, *, /)
      if (op == OP_ADD || op == OP_SUB || op == OP_MUL || op == OP_DIV) {
        if (!is_numeric(l->kind) || !is_numeric(r->kind)) {
          semantic_error(expression->line, ERR_SEM_TYPE,
                         "incompatible operand types for arithmetic operator");
        }
        if (l->kind == TYPE_INT && r->kind == TYPE_INT) {
          expression->inferred_type = create_primitive_type(TYPE_INT);
        } else {
          if (l->kind == TYPE_INT) {
            left_node->needs_int2float = true;
          }
          if (r->kind == TYPE_INT) {
            right_node->needs_int2float = true;
          }
          expression->inferred_type = create_primitive_type(TYPE_DOUBLE);
        }
        return expression->inferred_type;
      }

      // Relation operators (<, <=, >, >=)
      if (op == OP_LT || op == OP_LTE || op == OP_GT || op == OP_GTE) {
        if (l->kind == TYPE_STRING && r->kind == TYPE_STRING) {
          expression->inferred_type = create_primitive_type(TYPE_BOOL);
        } else if (is_numeric(l->kind) && is_numeric(r->kind)) {
          if (l->kind == TYPE_INT && r->kind == TYPE_DOUBLE) {
            left_node->needs_int2float = true;
          }
          if (r->kind == TYPE_INT && l->kind == TYPE_DOUBLE) {
            right_node->needs_int2float = true;
          }
          expression->inferred_type = create_primitive_type(TYPE_BOOL);
        } else {
          semantic_error(expression->line, ERR_SEM_TYPE,
                         "incompatible operand types for relational operator");
        }
        return expression->inferred_type;
      }

      // Equality / non-equality (==, !=)
      if (op == OP_EQ || op == OP_NEQ) {
        if (is_numeric(l->kind) && is_numeric(r->kind)) {
          if (l->kind == TYPE_INT && r->kind == TYPE_DOUBLE) {
            left_node->needs_int2float = true;
          }
          if (r->kind == TYPE_INT && l->kind == TYPE_DOUBLE) {
            right_node->needs_int2float = true;
          }
        } else if (!are_types_equal(l, r)) {
          semantic_error(expression->line, ERR_SEM_TYPE,
                         "incompatible operand types for equality operator");
        }
        expression->inferred_type = create_primitive_type(TYPE_BOOL);
        return expression->inferred_type;
      }

      // Logical operators (&&, ||)
      if (op == OP_AND || op == OP_OR) {
        if (l->kind != TYPE_BOOL || r->kind != TYPE_BOOL) {
          semantic_error(expression->line, ERR_SEM_TYPE,
                         "logical operators require Boolean operands");
        }
        expression->inferred_type = create_primitive_type(TYPE_BOOL);
        return expression->inferred_type;
      }
      break;
    }

    case AST_INTERP_STR: {
      for (int i = 0; i < expression->data.interp_str.part_count; i++) {
        analyze_expr(semantic_context, expression->data.interp_str.parts[i]);
      }
      expression->inferred_type = create_primitive_type(TYPE_STRING);
      return expression->inferred_type;
    }

    case AST_CALL: {
      if (expression->data.call.callee_expr != NULL) {
        Type* curr_type =
            analyze_expr(semantic_context, expression->data.call.callee_expr);
        if (curr_type == NULL || curr_type->kind != TYPE_FUNC) {
          semantic_error(expression->line, ERR_SEM_TYPE,
                         "expression is not a function and cannot be called");
        }

        for (int i = 0; i < expression->data.call.call_list_count; i++) {
          if (curr_type == NULL || curr_type->kind != TYPE_FUNC) {
            semantic_error(expression->line, ERR_SEM_CALL,
                           "lambda call expects a single argument list");
          }

          ArgList* arg_list = &expression->data.call.arg_lists[i];
          if (arg_list->arg_count != curr_type->param_count) {
            semantic_error(expression->line, ERR_SEM_CALL,
                           "wrong number of arguments in lambda call");
          }

          for (int j = 0; j < arg_list->arg_count; j++) {
            const Type* arg_type =
                analyze_expr(semantic_context, arg_list->args[j]);
            check_argument_type(curr_type->param_types[j], arg_list->args[j],
                                arg_type, expression->line);
          }

          curr_type = curr_type->return_type;
        }

        expression->inferred_type = clone_type(curr_type);
        return expression->inferred_type;
      } else {
        Symbol* symbol =
            scope_lookup(semantic_context->scope_stack,
                         expression->data.call.callee_name, expression->line);
        expression->symbol = symbol;

        if (symbol->entry_type == FUNCTION) {
          FunctionInfo* info = symbol->function_info;

          // Parameterless functions (list_count == 0) cannot be called with ()
          if (expression->data.call.call_list_count < info->list_count ||
              (info->list_count == 0 &&
               expression->data.call.call_list_count > 0)) {
            semantic_error(expression->line, ERR_SEM_CALL,
                           "wrong number of parameter lists in call to %s",
                           expression->data.call.callee_name);
          }

          // Type check for arguments of the function's own parameter lists
          for (int i = 0; i < info->list_count; i++) {
            ArgList* arg_list = &expression->data.call.arg_lists[i];
            const ParamList* param_list = &info->param_lists[i];

            if (arg_list->arg_count != param_list->param_count) {
              semantic_error(expression->line, ERR_SEM_CALL,
                             "wrong number of arguments in call to %s",
                             expression->data.call.callee_name);
            }

            for (int j = 0; j < arg_list->arg_count; j++) {
              const Type* arg_type =
                  analyze_expr(semantic_context, arg_list->args[j]);
              check_argument_type(param_list->param_types[j], arg_list->args[j],
                                  arg_type, expression->line);
            }
          }

          if (info->return_type->kind == TYPE_UNINFERRED) {
            infer_function_on_demand(semantic_context, symbol,
                                     expression->line);
          }

          // Support chained calls when a function returns a lambda (e.g.
          // make()(5))
          Type* curr_type = info->return_type;
          for (int i = info->list_count;
               i < expression->data.call.call_list_count; i++) {
            if (curr_type == NULL || curr_type->kind != TYPE_FUNC) {
              semantic_error(expression->line, ERR_SEM_CALL,
                             "wrong number of parameter lists in call to %s",
                             expression->data.call.callee_name);
            }

            ArgList* arg_list = &expression->data.call.arg_lists[i];
            if (arg_list->arg_count != curr_type->param_count) {
              semantic_error(expression->line, ERR_SEM_CALL,
                             "wrong number of arguments in call to %s",
                             expression->data.call.callee_name);
            }

            for (int j = 0; j < arg_list->arg_count; j++) {
              const Type* arg_type =
                  analyze_expr(semantic_context, arg_list->args[j]);
              check_argument_type(curr_type->param_types[j], arg_list->args[j],
                                  arg_type, expression->line);
            }

            curr_type = curr_type->return_type;
          }

          expression->inferred_type = clone_type(curr_type);
          return expression->inferred_type;
        } else {
          // Calling variable containing lambda (TYPE_FUNC), including chained
          // calls
          if (symbol->type == NULL || symbol->type->kind != TYPE_FUNC) {
            semantic_error(expression->line, ERR_SEM_TYPE,
                           "%s is not a function and cannot be called",
                           expression->data.call.callee_name);
          }

          Type* curr_type = symbol->type;
          for (int i = 0; i < expression->data.call.call_list_count; i++) {
            if (curr_type == NULL || curr_type->kind != TYPE_FUNC) {
              semantic_error(expression->line, ERR_SEM_CALL,
                             "lambda call expects a single argument list");
            }

            ArgList* arg_list = &expression->data.call.arg_lists[i];
            if (arg_list->arg_count != curr_type->param_count) {
              semantic_error(expression->line, ERR_SEM_CALL,
                             "wrong number of arguments in lambda call");
            }

            for (int j = 0; j < arg_list->arg_count; j++) {
              const Type* arg_type =
                  analyze_expr(semantic_context, arg_list->args[j]);
              check_argument_type(curr_type->param_types[j], arg_list->args[j],
                                  arg_type, expression->line);
            }

            curr_type = curr_type->return_type;
          }

          expression->inferred_type = clone_type(curr_type);
          return expression->inferred_type;
        }
      }
    }

    case AST_METHOD_CALL: {
      const Type* recv_type =
          analyze_expr(semantic_context, expression->data.call.receiver);
      const char* type_string = type_to_string(recv_type);
      if (type_string == NULL) {
        semantic_error(expression->line, ERR_SEM_TYPE,
                       "invalid receiver type for method %s",
                       expression->data.call.callee_name);
      }

      int key_length = snprintf(NULL, 0, "%s#%s", type_string,
                                expression->data.call.callee_name);
      char* key = xmalloc(key_length + 1);
      snprintf(key, key_length + 1, "%s#%s", type_string,
               expression->data.call.callee_name);

      Symbol* symbol =
          scope_lookup(semantic_context->scope_stack, key, expression->line);
      xfree(key);

      expression->symbol = symbol;
      FunctionInfo* info = symbol->function_info;

      if (expression->data.call.call_list_count < info->list_count ||
          (info->list_count == 0 &&
           expression->data.call.call_list_count > 0)) {
        semantic_error(expression->line, ERR_SEM_CALL,
                       "wrong number of parameter lists in call to method %s",
                       expression->data.call.callee_name);
      }

      // Type check for arguments
      for (int i = 0; i < info->list_count; i++) {
        ArgList* arg_list = &expression->data.call.arg_lists[i];
        const ParamList* param_list = &info->param_lists[i];

        if (arg_list->arg_count != param_list->param_count) {
          semantic_error(expression->line, ERR_SEM_CALL,
                         "wrong number of arguments in call to method %s",
                         expression->data.call.callee_name);
        }

        for (int j = 0; j < arg_list->arg_count; j++) {
          const Type* arg_type =
              analyze_expr(semantic_context, arg_list->args[j]);
          check_argument_type(param_list->param_types[j], arg_list->args[j],
                              arg_type, expression->line);
        }
      }

      if (info->return_type->kind == TYPE_UNINFERRED) {
        infer_function_on_demand(semantic_context, symbol, expression->line);
      }

      // Support chained calls if method returns a function type
      Type* curr_type = info->return_type;
      for (int i = info->list_count; i < expression->data.call.call_list_count;
           i++) {
        if (curr_type == NULL || curr_type->kind != TYPE_FUNC) {
          semantic_error(expression->line, ERR_SEM_CALL,
                         "wrong number of parameter lists in call to method %s",
                         expression->data.call.callee_name);
        }

        ArgList* arg_list = &expression->data.call.arg_lists[i];
        if (arg_list->arg_count != curr_type->param_count) {
          semantic_error(expression->line, ERR_SEM_CALL,
                         "wrong number of arguments in call to method %s",
                         expression->data.call.callee_name);
        }

        for (int j = 0; j < arg_list->arg_count; j++) {
          const Type* arg_type =
              analyze_expr(semantic_context, arg_list->args[j]);
          check_argument_type(curr_type->param_types[j], arg_list->args[j],
                              arg_type, expression->line);
        }

        curr_type = curr_type->return_type;
      }

      expression->inferred_type = clone_type(curr_type);
      return expression->inferred_type;
    }

    case AST_LAMBDA: {
      ParamList* params = &expression->data.lambda.params;

      // Check for duplicate param names of lambda
      for (int i = 0; i < params->param_count; i++) {
        for (int j = 0; j < i; j++) {
          if (strcmp(params->param_names[i], params->param_names[j]) == 0) {
            semantic_error(expression->line, ERR_SEM_REDEFINITION,
                           "duplicate parameter name %s in lambda",
                           params->param_names[i]);
          }
        }
      }

      bool prev_in_lambda = semantic_context->in_lambda;
      semantic_context->in_lambda = true;

      // can_bubble = false prevents lambda from reading local variables from
      // outside scopes (no closures)
      scope_push(semantic_context->scope_stack, false);

      for (int i = 0; i < params->param_count; i++) {
        params->param_symbols[i] = register_param(
            semantic_context->scope_stack, params->param_names[i],
            params->param_types[i], expression->line);
      }

      Type* body_return_type = NULL;
      ASTNode* body = expression->data.lambda.body;

      // Block-indented or one-line lambda body
      if (body->kind == AST_BLOCK) {
        for (int i = 0; i < body->data.block.count; i++) {
          analyze_stmt(semantic_context, body->data.block.items[i],
                       semantic_context->scope_stack);
        }

        if (body->data.block.count == 0) {
          body_return_type = create_primitive_type(TYPE_UNIT);
        } else {
          ASTNode* last_item =
              body->data.block.items[body->data.block.count - 1];
          if (last_item->kind == AST_IF) {
            // If a block lambda ends with an if statement, all branches must
            // yield Unit
            if (!stmt_branches_yield_unit(last_item)) {
              semantic_error(last_item->line, ERR_SEM_TYPE,
                             "invalid if statement at the end of lambda block");
            }
            body_return_type = create_primitive_type(TYPE_UNIT);
          } else if (last_item->inferred_type != NULL) {
            body_return_type = clone_type(last_item->inferred_type);
          } else {
            body_return_type = create_primitive_type(TYPE_UNIT);
          }
        }
      } else {
        const Type* expr_type = analyze_expr(semantic_context, body);
        body_return_type = clone_type(expr_type);
      }

      scope_pop(semantic_context->scope_stack);
      semantic_context->in_lambda = prev_in_lambda;

      // Result TYPE_FUNC
      Type* lambda_type = create_primitive_type(TYPE_FUNC);
      lambda_type->param_count = params->param_count;
      if (params->param_count > 0) {
        lambda_type->param_types = xmalloc(sizeof(Type*) * params->param_count);
        for (int i = 0; i < params->param_count; i++) {
          lambda_type->param_types[i] = clone_type(params->param_types[i]);
        }
      }
      lambda_type->return_type = body_return_type;

      expression->inferred_type = lambda_type;
      return expression->inferred_type;
    }

    default:
      break;
  }

  expression->inferred_type = create_primitive_type(TYPE_UNIT);
  return expression->inferred_type;
}

static void process_block_stmt(SemanticContext* semantic_context,
                               ASTNode* statement, ScopeStack* scope_stack) {
  // Create new scope of the block
  scope_push(scope_stack, true);

  // Recursively call analyze_stmt to all statements inside the block
  for (int i = 0; i < statement->data.block.count; i++) {
    analyze_stmt(semantic_context, statement->data.block.items[i], scope_stack);
  }

  scope_pop(scope_stack);
}

static Symbol* register_variable(ASTNode* statement, const char* name,
                                 ScopeStack* scope_stack) {
  Symbol* variable = xmalloc(sizeof(Symbol));

  variable->type = clone_type(statement->data.var_decl.declared_type);
  variable->entry_type = statement->data.var_decl.is_mutable ? VAR : VAL;
  variable->is_declared = true;
  variable->is_mutable = statement->data.var_decl.is_mutable;
  variable->codegen_name = generate_var_name(scope_stack, name);
  variable->function_info = NULL;
  variable->receiver_type = NULL;

  char* key = xmalloc(strlen(name) + 1);
  strcpy(key, name);
  scope_insert(scope_stack, variable, key, statement->line);

  return variable;
}

static void process_var_decl(SemanticContext* semantic_context,
                             ASTNode* statement, ScopeStack* scope_stack) {
  ASTNode* init_expr = statement->data.var_decl.init_expr;
  const Type* init_type = analyze_expr(semantic_context, init_expr);

  if (statement->data.var_decl.declared_type == NULL) {
    if (init_expr != NULL && init_expr->kind == AST_IDENT &&
        init_expr->symbol != NULL &&
        init_expr->symbol->entry_type == FUNCTION &&
        init_expr->symbol->function_info->list_count > 0) {
      semantic_error(statement->line, ERR_SEM_TYPE,
                     "regular function %s must be assigned to an explicitly "
                     "typed variable",
                     init_expr->data.ident.name);
    }
    statement->data.var_decl.declared_type = clone_type(init_type);
  } else {
    // Check implicit conversion Int -> Double
    if (statement->data.var_decl.declared_type->kind == TYPE_DOUBLE &&
        init_type->kind == TYPE_INT) {
      statement->data.var_decl.init_expr->needs_int2float = true;
    } else if (!are_types_equal(init_type,
                                statement->data.var_decl.declared_type)) {
      // If there was other type declared for variable, throw error
      semantic_error(statement->line, ERR_SEM_TYPE,
                     "assigning value of incompatible type to variable %s",
                     statement->data.var_decl.name);
    }
  }

  Symbol* variable =
      register_variable(statement, statement->data.var_decl.name, scope_stack);
  statement->symbol = variable;
}

static void process_assign(SemanticContext* semantic_context,
                           ASTNode* statement, ScopeStack* scope_stack) {
  Symbol* target = scope_lookup(scope_stack, statement->data.assign.target_name,
                                statement->line);

  // Assigning function to a variable
  if (target->entry_type == FUNCTION) {
    semantic_error(statement->line, ERR_SEM_IMMUTABLE,
                   "cannot assign function to a variable");
  }

  // Assigning value to immutable variable
  if (!target->is_mutable) {
    semantic_error(statement->line, ERR_SEM_IMMUTABLE,
                   "variable %s is not mutable",
                   statement->data.assign.target_name);
  }

  const Type* right_side =
      analyze_expr(semantic_context, statement->data.assign.value_expr);

  // Check implicit conversion Int -> Double
  if (target->type->kind == TYPE_DOUBLE && right_side->kind == TYPE_INT) {
    statement->data.assign.value_expr->needs_int2float = true;
  } else if (!are_types_equal(right_side, target->type)) {
    // Otherwise check left and right type
    semantic_error(statement->line, ERR_SEM_TYPE,
                   "assigning value of incompatible type to variable %s",
                   statement->data.assign.target_name);
  }

  statement->symbol = target;
}

static void process_if(SemanticContext* semantic_context, ASTNode* statement,
                       ScopeStack* scope_stack) {
  const Type* cond =
      analyze_expr(semantic_context, statement->data.if_stmt.condition);

  // Check if expression in condition returns Boolean value
  if (cond->kind != TYPE_BOOL) {
    semantic_error(statement->line, ERR_SEM_TYPE,
                   "condition doesn't evaluate as Boolean value");
  }

  // Recursively process 'then' branch
  analyze_stmt(semantic_context, statement->data.if_stmt.then_branch,
               scope_stack);

  // If present, process 'else' branch as well
  if (statement->data.if_stmt.else_branch != NULL) {
    analyze_stmt(semantic_context, statement->data.if_stmt.else_branch,
                 scope_stack);
  }
}

static void process_while(SemanticContext* semantic_context, ASTNode* statement,
                          ScopeStack* scope_stack) {
  const Type* cond =
      analyze_expr(semantic_context, statement->data.while_stmt.condition);

  // Check if expression in condition returns Boolean value
  if (cond->kind != TYPE_BOOL) {
    semantic_error(statement->line, ERR_SEM_TYPE,
                   "condition doesn't evaluate as Boolean value");
  }

  // Recursively process cycle body
  analyze_stmt(semantic_context, statement->data.while_stmt.body, scope_stack);
}

static void process_return(SemanticContext* semantic_context,
                           ASTNode* statement) {
  // If we are in lambda, return error since lambda cannot have return statement
  if (semantic_context->in_lambda) {
    semantic_error(statement->line, ERR_SEM_OTHER,
                   "lambda cannot have return statement");
  }

  if (!semantic_context->current_function->has_explicit_return_type) {
    semantic_error(statement->line, ERR_SEM_TYPE,
                   "return statement in function without explicit return type");
  }

  // RETURN without expression
  if (statement->data.ret_stmt.expr == NULL) {
    // If function doesn't have return type set yet, set it now to TYPE_UNIT
    // (still valid)
    if (semantic_context->current_function->return_type->kind ==
        TYPE_UNINFERRED) {
      semantic_context->current_function->return_type->kind = TYPE_UNIT;
    } else if (semantic_context->current_function->return_type->kind !=
               TYPE_UNIT) {
      // If function has different return type than TYPE_UNIT, throw error
      semantic_error(
          statement->line, ERR_SEM_TYPE, "missing return expression of type %s",
          type_to_string(semantic_context->current_function->return_type));
    }
  } else {
    // RETURN with expression
    const Type* expression =
        analyze_expr(semantic_context, statement->data.ret_stmt.expr);

    // In a function with explicit return type Unit, return value is evaluated
    // and discarded
    if (semantic_context->current_function->return_type->kind == TYPE_UNIT) {
      return;
    }
    if (semantic_context->current_function->return_type->kind ==
        TYPE_UNINFERRED) {
      xfree(semantic_context->current_function->return_type);
      semantic_context->current_function->return_type = clone_type(expression);
    } else if (semantic_context->current_function->return_type->kind ==
                   TYPE_DOUBLE &&
               expression->kind == TYPE_INT) {
      // Implicit conversion Int -> Double
      statement->data.ret_stmt.expr->needs_int2float = true;
    } else if (!are_types_equal(
                   expression,
                   semantic_context->current_function->return_type)) {
      // Incompatibility of declared return type and expression return type
      semantic_error(statement->line, ERR_SEM_TYPE, "incompatible return type");
    }
  }
}

static void analyze_stmt(SemanticContext* semantic_context, ASTNode* statement,
                         ScopeStack* scope_stack) {
  switch (statement->kind) {
    case AST_BLOCK:
      process_block_stmt(semantic_context, statement, scope_stack);
      break;
    case AST_VAR_DECL:
      process_var_decl(semantic_context, statement, scope_stack);
      break;
    case AST_ASSIGN:
      process_assign(semantic_context, statement, scope_stack);
      break;
    case AST_IF:
      process_if(semantic_context, statement, scope_stack);
      break;
    case AST_WHILE:
      process_while(semantic_context, statement, scope_stack);
      break;
    case AST_RETURN:
      process_return(semantic_context, statement);
      break;
    default:
      // If statement is pure expression, send it directly to analyze_expr
      analyze_expr(semantic_context, statement);
      break;
  }
}

static void process_func_body(SemanticContext* semantic_context,
                              ASTNode** nodes, int nodes_count,
                              ScopeStack* scope_stack, int func_line) {
  // Iterate through all statements inside the function body recursively
  for (int i = 0; i < nodes_count; i++) {
    analyze_stmt(semantic_context, nodes[i], scope_stack);
  }

  FunctionInfo* current_function = semantic_context->current_function;

  // Empty function body -> return type is TYPE_UNIT
  if (nodes_count == 0) {
    if (current_function->return_type->kind == TYPE_UNINFERRED) {
      xfree(current_function->return_type);
      current_function->return_type = create_primitive_type(TYPE_UNIT);
    } else if (current_function->return_type->kind != TYPE_UNIT) {
      semantic_error(func_line, ERR_SEM_TYPE,
                     "missing return value in non-Unit function");
    }
    return;
  }

  ASTNode* last_item = nodes[nodes_count - 1];

  // Return statement was already processed (if present)
  if (last_item->kind == AST_RETURN) {
    return;
  }

  // Special handling when function body ends with an 'if' statement
  if (last_item->kind == AST_IF) {
    if (stmt_always_returns(last_item)) {
      return;
    }
    if (current_function->has_explicit_return_type &&
        current_function->return_type->kind == TYPE_UNIT) {
      return;
    }
    if (!current_function->has_explicit_return_type &&
        stmt_branches_yield_unit(last_item)) {
      xfree(current_function->return_type);
      current_function->return_type = create_primitive_type(TYPE_UNIT);
      return;
    }
    semantic_error(last_item->line, ERR_SEM_TYPE,
                   "invalid if statement at the end of function");
  }

  // Determine type of last statement / expression in block
  // Expression have inferred_type set, statements have type TYPE_UNIT
  TypeKind last_kind = (last_item->inferred_type != NULL)
                           ? last_item->inferred_type->kind
                           : TYPE_UNIT;

  // Function hasn't explicit return type - determine from last statement /
  // expression
  if (current_function->return_type->kind == TYPE_UNINFERRED) {
    xfree(current_function->return_type);
    if (last_item->inferred_type != NULL) {
      current_function->return_type = clone_type(last_item->inferred_type);
    } else {
      current_function->return_type = create_primitive_type(TYPE_UNIT);
    }
  } else if (current_function->return_type->kind != TYPE_UNIT) {
    // Function has explicit return type, compare it with last statement /
    // expression
    if (current_function->return_type->kind == TYPE_DOUBLE &&
        last_kind == TYPE_INT) {
      last_item->needs_int2float = true;
    } else if (last_item->inferred_type == NULL ||
               !are_types_equal(last_item->inferred_type,
                                current_function->return_type)) {
      semantic_error(
          last_item->line, ERR_SEM_TYPE,
          "incompatible implicit return type at the end of function");
    }
  }
}

static bool ast_calls_func(ASTNode* node, const char* target_name, int depth) {
  if (node == NULL || depth > 32) return false;
  switch (node->kind) {
    case AST_CALL: {
      // Recursion check
      if (ast_calls_func(node->data.call.callee_expr, target_name, depth + 1))
        return true;
      // Check if symbol is FUNCTION (local variable or parameter)
      bool is_var_call =
          (node->symbol != NULL && node->symbol->entry_type != FUNCTION);
      if (!is_var_call && node->data.call.callee_name &&
          strcmp(node->data.call.callee_name, target_name) == 0)
        return true;
      for (int i = 0; i < node->data.call.call_list_count; i++)
        for (int j = 0; j < node->data.call.arg_lists[i].arg_count; j++)
          if (ast_calls_func(node->data.call.arg_lists[i].args[j], target_name,
                             depth + 1))
            return true;
      if (!is_var_call && g_ast_root && node->data.call.callee_name) {
        for (int i = 0; i < g_ast_root->data.block.count; i++) {
          ASTNode* it = g_ast_root->data.block.items[i];
          if (it->kind == AST_FUNC_DEF &&
              strcmp(it->data.func_def.name, node->data.call.callee_name) == 0)
            if (ast_calls_func(it->data.func_def.body, target_name, depth + 1))
              return true;
        }
      }
      return false;
    }
    case AST_IDENT:
      // Check if symbol is FUNCTION (local variable or parameter)
      if (node->symbol != NULL && node->symbol->entry_type != FUNCTION)
        return false;
      return (node->data.ident.name &&
              strcmp(node->data.ident.name, target_name) == 0);
    case AST_METHOD_CALL:
      if (ast_calls_func(node->data.call.receiver, target_name, depth + 1))
        return true;
      for (int i = 0; i < node->data.call.call_list_count; i++)
        for (int j = 0; j < node->data.call.arg_lists[i].arg_count; j++)
          if (ast_calls_func(node->data.call.arg_lists[i].args[j], target_name,
                             depth + 1))
            return true;
      return false;
    case AST_BLOCK:
      for (int i = 0; i < node->data.block.count; i++)
        if (ast_calls_func(node->data.block.items[i], target_name, depth + 1))
          return true;
      return false;
    case AST_VAR_DECL:
      return ast_calls_func(node->data.var_decl.init_expr, target_name,
                            depth + 1);
    case AST_ASSIGN:
      return ast_calls_func(node->data.assign.value_expr, target_name,
                            depth + 1);
    case AST_IF:
      return ast_calls_func(node->data.if_stmt.condition, target_name,
                            depth + 1) ||
             ast_calls_func(node->data.if_stmt.then_branch, target_name,
                            depth + 1) ||
             ast_calls_func(node->data.if_stmt.else_branch, target_name,
                            depth + 1);
    case AST_WHILE:
      return ast_calls_func(node->data.while_stmt.condition, target_name,
                            depth + 1) ||
             ast_calls_func(node->data.while_stmt.body, target_name, depth + 1);
    case AST_RETURN:
      return ast_calls_func(node->data.ret_stmt.expr, target_name, depth + 1);
    case AST_BIN_OP:
      return ast_calls_func(node->data.bin_op.left, target_name, depth + 1) ||
             ast_calls_func(node->data.bin_op.right, target_name, depth + 1);
    case AST_UNARY_OP:
      return ast_calls_func(node->data.unary_op.operand, target_name,
                            depth + 1);
    case AST_LAMBDA:
      // Filter out covering by parameter
      for (int i = 0; i < node->data.lambda.params.param_count; i++) {
        if (strcmp(node->data.lambda.params.param_names[i], target_name) == 0)
          return false;
      }
      return ast_calls_func(node->data.lambda.body, target_name, depth + 1);
    case AST_INTERP_STR:
      for (int i = 0; i < node->data.interp_str.part_count; i++)
        if (ast_calls_func(node->data.interp_str.parts[i], target_name,
                           depth + 1))
          return true;
      return false;
    default:
      return false;
  }
}

static void decorate_func_def(SemanticContext* semantic_context, ASTNode* node,
                              ScopeStack* scope_stack,
                              const char* receiver_name) {
  // Skip if function was already decorated on demand during a forward call
  if (node->symbol->function_info->codegen_label != NULL) {
    return;
  }

  semantic_context->current_function = node->symbol->function_info;

  // Set unique name for the function based on if it is main or not
  char* label;

  if (node->data.func_def.is_main) {
    label = xmalloc(strlen("$main") + 1);
    strcpy(label, "$main");
  } else if (node->symbol->receiver_type != NULL) {
    // ext$Int$foo
    const char* type_string = type_to_string(node->symbol->receiver_type);
    int len =
        snprintf(NULL, 0, "ext$%s$%s", type_string, node->data.func_def.name);
    label = xmalloc(len + 1);
    snprintf(label, len + 1, "ext$%s$%s", type_string,
             node->data.func_def.name);
  } else {
    // fn$foo
    label = xmalloc(strlen("fn$") + strlen(node->data.func_def.name) + 1);
    sprintf(label, "fn$%s", node->data.func_def.name);
  }
  node->symbol->function_info->codegen_label = label;

  // Create new scope on scope stack for new function (can bubble = false allows
  // to bubble only directly to global scope)
  scope_push(scope_stack, false);

  // Applies only for extension methods
  if (node->symbol->receiver_type != NULL && receiver_name != NULL) {
    node->symbol->function_info->receiver_symbol = register_param(
        scope_stack, receiver_name, node->symbol->receiver_type, node->line);
  }

  // Register all param lists
  for (int i = 0; i < node->symbol->function_info->list_count; i++) {
    const ParamList* current_list =
        &node->symbol->function_info->param_lists[i];

    for (int j = 0; j < current_list->param_count; j++) {
      current_list->param_symbols[j] =
          register_param(scope_stack, current_list->param_names[j],
                         current_list->param_types[j], node->line);
    }
  }

  // If function body is indented block
  if (node->data.func_def.body->kind == AST_BLOCK) {
    process_func_body(
        semantic_context, node->data.func_def.body->data.block.items,
        node->data.func_def.body->data.block.count, scope_stack, node->line);
  } else {
    // Otherwise evaluate the one-line expression
    const Type* body_type =
        analyze_expr(semantic_context, node->data.func_def.body);

    if (semantic_context->current_function->return_type->kind ==
        TYPE_UNINFERRED) {
      xfree(semantic_context->current_function->return_type);
      semantic_context->current_function->return_type = clone_type(body_type);
    } else if (semantic_context->current_function->return_type->kind !=
               TYPE_UNIT) {
      if (semantic_context->current_function->return_type->kind ==
              TYPE_DOUBLE &&
          body_type->kind == TYPE_INT) {
        // Implicit conversion Int -> Double
        node->data.func_def.body->needs_int2float = true;
      } else if (!are_types_equal(
                     body_type,
                     semantic_context->current_function->return_type)) {
        // Incompatibility of declared return type and expression return type
        semantic_error(node->line, ERR_SEM_TYPE, "incompatible return type");
      }
    }
  }

  if (!node->symbol->function_info->has_explicit_return_type &&
      node->symbol->receiver_type == NULL &&
      ast_calls_func(node->data.func_def.body, node->data.func_def.name, 0)) {
    semantic_error(node->line, ERR_SEM_TYPE,
                   "recursive function %s must have an explicit return type",
                   node->data.func_def.name);
  }

  if (node->data.func_def.is_main &&
      semantic_context->current_function->return_type->kind != TYPE_UNIT) {
    semantic_error(node->line, ERR_SEM_TYPE,
                   "main function needs to have return type of Unit");
  }

  // Pop the function scope and unset current function in context
  scope_pop(scope_stack);
  semantic_context->current_function = NULL;
}

void scope_stack_init(ScopeStack* scope_stack) {
  // Initialize global scope
  Scope* global_scope = xmalloc(sizeof(Scope));
  Symtable* global_table = xmalloc(sizeof(Symtable));
  init_symtable(global_table);
  global_scope->parent = NULL;
  global_scope->symtable = global_table;
  global_scope->can_bubble = false;

  scope_stack->global = global_scope;
  scope_stack->stack_top = global_scope;
  scope_stack->variable_counter = 0;
  g_popped_scopes = NULL;

  // Push all built-in functions to global scope
  push_builtins(scope_stack);
}

void scope_push(ScopeStack* scope_stack, bool can_bubble) {
  Scope* scope = xmalloc(sizeof(Scope));
  Symtable* table = xmalloc(sizeof(Symtable));
  init_symtable(table);
  scope->parent = scope_stack->stack_top;
  scope->symtable = table;
  scope->can_bubble = can_bubble;

  scope_stack->stack_top = scope;
}

void scope_pop(ScopeStack* scope_stack) {
  Scope* old_stack_top = scope_stack->stack_top;
  if (old_stack_top == scope_stack->global) {
    return;
  }

  // Keep popped scopes alive until scope_stack_free so AST symbol pointers
  // remain valid for codegen
  scope_stack->stack_top = old_stack_top->parent;
  old_stack_top->parent = g_popped_scopes;
  g_popped_scopes = old_stack_top;
}

void scope_insert(ScopeStack* scope_stack, Symbol* symbol, char* name,
                  int line) {
  Scope* stack_top = scope_stack->stack_top;
  bool is_duplicate = !symtable_append(stack_top->symtable, symbol, name);

  if (is_duplicate) {
    semantic_error(line, ERR_SEM_REDEFINITION, "redefinition of variable %s",
                   name);
  }
}

Symbol* scope_lookup(ScopeStack* scope_stack, char* name, int line) {
  Scope* stack_top = scope_stack->stack_top;
  SymtableSlot* target = NULL;

  while (stack_top != NULL) {
    target = symtable_search(stack_top->symtable, name);

    if (target != NULL) {
      return target->symbol;
    }

    if (!stack_top->can_bubble && stack_top != scope_stack->global) {
      stack_top = scope_stack->global;
    } else {
      stack_top = stack_top->parent;
    }
  }

  semantic_error(line, ERR_SEM_UNDEFINED, "undefined variable %s", name);

  return NULL;
}

void scope_stack_free(ScopeStack* scope_stack) {
  while (scope_stack->stack_top != scope_stack->global) {
    scope_pop(scope_stack);
  }

  // Free all popped local scopes kept alive for codegen
  Scope* curr = g_popped_scopes;
  while (curr != NULL) {
    Scope* next = curr->parent;
    symtable_free(curr->symtable);
    xfree(curr);
    curr = next;
  }
  g_popped_scopes = NULL;

  // Free the global scope also
  symtable_free(scope_stack->global->symtable);
  xfree(scope_stack->global);
  scope_stack->stack_top = NULL;
  scope_stack->global = NULL;
}

void semantic_context_init(SemanticContext* semantic_context,
                           ScopeStack* scope_stack) {
  semantic_context->current_function = NULL;
  semantic_context->scope_stack = scope_stack;
  semantic_context->in_lambda = false;
  semantic_context->main_count = 0;
}

void first_iteration(SemanticContext* semantic_context, ASTNode* ast_root,
                     ScopeStack* scope_stack) {
  // All items in top-level scope
  ASTNode** items = ast_root->data.block.items;

  for (int i = 0; i < ast_root->data.block.count; i++) {
    switch (items[i]->kind) {
      case AST_FUNC_DEF:
        process_func_def(semantic_context, items[i], scope_stack);
        break;
      case AST_EXT_BLOCK:
        process_ext_block(items[i]->data.block.items,
                          items[i]->data.block.count,
                          items[i]->data.block.receiver_type,
                          items[i]->data.block.receiver_name, scope_stack);
        break;
      default:
        break;
    }
  }
}

void second_iteration(SemanticContext* semantic_context, ASTNode* ast_root,
                      ScopeStack* scope_stack) {
  // Start on global level of scope stack
  scope_stack->stack_top = scope_stack->global;

  // All items in top-level scope
  ASTNode** items = ast_root->data.block.items;

  for (int i = 0; i < ast_root->data.block.count; i++) {
    switch (items[i]->kind) {
      case AST_FUNC_DEF:
        decorate_func_def(semantic_context, items[i], scope_stack, NULL);
        break;
      case AST_EXT_BLOCK:
        for (int j = 0; j < items[i]->data.block.count; j++) {
          decorate_func_def(semantic_context, items[i]->data.block.items[j],
                            scope_stack, items[i]->data.block.receiver_name);
        }
        break;
      default:
        break;
    }
  }
}

void semantic_analyze(ASTNode* ast_root, ScopeStack* scope_stack) {
  g_ast_root = ast_root;

  // Initialize semantic analysis
  scope_stack_init(scope_stack);
  SemanticContext semantic_context;
  semantic_context_init(&semantic_context, scope_stack);

  // First, shallow iteration - just top-level analysis
  first_iteration(&semantic_context, ast_root, scope_stack);

  if (semantic_context.main_count == 0) {
    fprintf(stderr, "Semantic error: no function is annotated as main\n");
    exit(ERR_SEM_UNDEFINED);
  }

  // Second, deep iteration - analysis of data types, function bodies etc.
  second_iteration(&semantic_context, ast_root, scope_stack);
}