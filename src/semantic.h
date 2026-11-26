/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file semantic.h
 * @brief Header file for the semantic analyzer
 *
 * @author Radovan Psotny (xpsotnr00)
 */

#ifndef SEMANTIC_H
#define SEMANTIC_H

#include "ast.h"
#include "error.h"
#include "symtable.h"
#include "utils.h"

typedef struct Scope {
  struct Scope* parent;
  Symtable* symtable;
  bool can_bubble;
} Scope;

typedef struct {
  Scope* global;
  Scope* stack_top;
  int variable_counter;
} ScopeStack;

typedef struct {
  ScopeStack* scope_stack;
  FunctionInfo* current_function;
  bool in_lambda;
  int main_count;
} SemanticContext;

void scope_stack_init(ScopeStack* scope_stack);
void scope_push(ScopeStack* scope_stack, bool can_bubble);
void scope_pop(ScopeStack* scope_stack);
void scope_insert(ScopeStack* scope_stack, Symbol* symbol, char* name,
                  int line);
Symbol* scope_lookup(ScopeStack* scope_stack, char* name, int line);
void scope_stack_free(ScopeStack* scope_stack);
void semantic_context_init(SemanticContext* semantic_context,
                           ScopeStack* scope_stack);
void semantic_analyze(ASTNode* ast_root, ScopeStack* scope_stack);
void first_iteration(SemanticContext* semantic_context, ASTNode* ast_root,
                     ScopeStack* scope_stack);

#endif