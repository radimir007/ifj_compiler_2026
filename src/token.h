/** 
 * Project: Implementace překladače imperativního jazyka IFJ26 
 * 
 * @file token.h
 * @brief Header file including enum of token types and 
 * structure for single lexical token
 * 
 * @author Martin Viktor (xviktom00) 
*/

#ifndef TOKEN_H
#define TOKEN_H

/**
 * @enum TokenType
 * @brief Enum of all token types used by lexer and scanner.
 * 
 * Contains: Literals, Identifier, Keywords, Operators and Special token types
 */
typedef enum {
    // Literals
    TOK_INT_LIT,
    TOK_DOUBLE_LIT,
    TOK_STRING_LIT,
    TOK_UNIT_LIT,
    TOK_TRUE,           // (BOOLTHEN)
    TOK_FALSE,          // (BOOLTHEN)

    // Identifier
    TOK_ID,

    // Keywords
    TOK_DEF, TOK_DO, TOK_DOUBLE, TOK_ELSE,
    TOK_IF, TOK_IMPORT, TOK_INT, TOK_RETURN,
    TOK_STRING, TOK_THEN, TOK_UNIT, TOK_VAL,
    TOK_VAR, TOK_WHILE,
    
    // Expansions
    TOK_BOOLEAN, TOK_EXTENSION,
    TOK_INTERP_START,   // s" or s""" (INTERPOLATEDS)
    TOK_INTERP_RAW,     // raw string part (INTERPOLATEDS)
    TOK_INTERP_END,     // end of interpolated string (INTERPOLATEDS)

    // Operators
    TOK_PLUS,           // +
    TOK_MINUS,          // -
    TOK_STAR,           // *
    TOK_SLASH,          // /
    TOK_LT,             // <
    TOK_LE,             // <=
    TOK_GT,             // >
    TOK_GE,             // >=
    TOK_EQ,             // ==
    TOK_NEQ,            // !=
    TOK_ASSIGN,         // =
    TOK_ARROW,          // =>    (LAMBDAS)
    TOK_DOT,            // .
    TOK_COLON,          // :
    TOK_COMMA,          // ,
    TOK_SEMICOLON,      // ;
    TOK_LPAREN,         // (
    TOK_RPAREN,         // )
    TOK_LBRACE,         // {     (INTERPOLATEDS)
    TOK_RBRACE,         // }     (INTERPOLATEDS)
    TOK_AT,             // @     (@main)
    TOK_DOLLAR,         // $     (INTERPOLATEDS)
    TOK_NEG,            // !     (BOOLTHEN)
    TOK_AND,            // &&    (BOOLTHEN)
    TOK_OR,             // ||    (BOOLTHEN)

    // Special
    TOK_NEWLINE,       // End of line
    TOK_INDENT,        // (tab) Increase of indentation level
    TOK_DEDENT,        // Decrease of indentation level
    TOK_EOF,           // End of file
} TokenType;

/**
 * @struct Token
 * @brief Structure for a single lexical token, containing its type, 
 * attribute and location (line, col)
 */
typedef struct {
    TokenType type;
    union {
        long long int_val;
        double double_val;
        char *string_val;
    } attribute;
    int line;
    int col;
} Token;

#endif // TOKEN_H