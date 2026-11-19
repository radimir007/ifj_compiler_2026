/**
 * Project: Implementace prekladace imperativniho jazyka IFJ26
 *
 * @file main.c
 * @brief Main entry point of the compiler.
 *
 * @author Radovan Psotny (xpsotnr00)
 * @author Markus Sedmak (xsedmam00)
 * @author Jakub Glezl (xglezlj00)
 * @author Martin Viktor (xviktom00)
 */

#include "ast.h"
#include "parser.h"
#include "scanner.h"
#include "semantic.h"
#include "codegen.h"

int main(void) {
  Scanner scanner;
  scanner_init(&scanner, stdin);

  ASTNode* root_node = parse(&scanner);

  ScopeStack scope_stack;
  semantic_analyze(root_node, &scope_stack);

  codegen(root_node);

  scope_stack_free(&scope_stack);
  ast_free(root_node);
  scanner_buffer_destroy(&scanner);
  
  return 0;
}
