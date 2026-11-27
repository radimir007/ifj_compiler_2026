/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file expr_parser.h
 * @brief Header file for precedence expression parser
 *
 * @author Markus Sedmak (xsedmam00)
 */

#ifndef EXPR_PARSER_H
#define EXPR_PARSER_H

#include "ast.h"
#include "error.h"
#include "parser.h"
#include "token.h"
#include "utils.h"

/**
 * @brief Parses an expression using precedence syntactic analysis (bottom-up)
 *
 * @param p Pointer to the parser structure
 * @return ASTNode* returns AST node on success, or terminates with exit code 2
 * on syntax error
 */
ASTNode* parse_expr(Parser* p);

#endif  // EXPR_PARSER_H