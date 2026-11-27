/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file parser.h
 * @brief Header file for recursive descent syntax analyzer
 *
 * @author Markus Sedmak (xsedmam00)
 * @author Radovan Psotný (xpsotnr00)
 */

#ifndef PARSER_H
#define PARSER_H
#define LOOKAHEAD_MAX 4

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "ast.h"
#include "error.h"
#include "scanner.h"
#include "token.h"
#include "utils.h"

typedef struct {
  Scanner* scanner;
  Token current_token;
  Token lookahead_buf[LOOKAHEAD_MAX];
  int lookahead_count;
} Parser;

ASTNode* parse(Scanner* scanner);
void next_token(Parser* p);
Token peek_token(Parser* p);
Token peek_token_nth(Parser* p, int n);
void check_token(Parser* p, TokenType expected, const char* err_msg);

ASTNode* parse_call_or_tail(Parser* p, ASTNode* current_node);
ASTNode* parse_lambda_body(Parser* p);
ASTNode* parse_lambda_expr(Parser* p);
ASTNode* parse_interp_body(Parser* p);

#endif  // PARSER_H