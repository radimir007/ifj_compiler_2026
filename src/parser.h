/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file parser.h
 * @brief Header file for recursive descent syntax analyzer
 * 
 * @author Markus Sedmák (xsedmam00)
 */

#ifndef PARSER_H
#define PARSER_H

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "ast.h"
#include "scanner.h"
#include "token.h"


typedef struct {
    Scanner *scanner;
    Token current_token;
    
} Parser;


ASTNode* parse(Scanner *scanner);
void next_token(Parser *p);
void check_call_or_tail(Parser *p);
#endif // PARSER_H