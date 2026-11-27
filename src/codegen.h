/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file codegen.h
 * @brief Interface for IFJcode26 intermediate code generation.
 *
 * @author Martin Viktor (xviktom00)
 */

#ifndef CODEGEN_H
#define CODEGEN_H

#include <stdbool.h>
#include <stdio.h>

#include "ast.h"
#include "symtable.h"
#include "utils.h"

/**
 * @brief Generates IFJcode26 target code for the decorated AST and writes it to
 * a stream.
 *
 * Traverses the top-level program AST produced by the parser and decorated by
 * the semantic analyzer, emitting the runtime bootstrap, built-in routines,
 * user functions, extension methods, and lambda functions in IFJcode26 format.
 *
 * @param ast_root Root AST node of kind AST_PROGRAM
 * @param out Output file stream (defaults to stdout if NULL)
 */
void codegen_generate(ASTNode* ast_root, FILE* out);

/**
 * @brief Convenience wrapper that generates IFJcode26 target code to stdout.
 *
 * @param ast_root Root AST node of kind AST_PROGRAM
 */
void codegen(ASTNode* ast_root);

#endif  // CODEGEN_H
