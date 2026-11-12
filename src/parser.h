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
#define LOOKAHEAD_MAX 4

#include "scanner.h"
#include "token.h"


typedef struct {
    Scanner *scanner;
    Token current_token;
    Token lookahead_buf[LOOKAHEAD_MAX];
    int lookahead_count;
} Parser;


int parse(Scanner *scanner);
void next_token(Parser *p);
Token peek_token(Parser *p);
Token peek_token_nth(Parser *p, int n);
void check_token(Parser *p, TokenType expected, const char *err_msg);
void check_call_or_tail(Parser *p);
void check_expr(Parser *p);
void check_statement(Parser *p);
#endif // PARSER_H