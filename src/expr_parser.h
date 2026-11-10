/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file expr_parser.h
 * @brief Header file for precedence expression parser
 * 
 * @author Markus Sedmák (xsedmam00)
 */

#ifndef EXPR_PARSER_H
#define EXPR_PARSER_H

#include "parser.h"

/**
 * @brief Parses an expression using precedence syntactic analysis (bottom-up)
 * 
 * @param p Pointer to the parser structure
 * @return int Returns 0 on success, or terminates with exit code 2 on syntax error
 */
int parse_expr(Parser *p);

#endif // EXPR_PARSER_H