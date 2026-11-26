/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file error.h
 * @brief Header file for error handling helpers
 *
 * @author Radovan Psotny (xpsotnr00)
 * @author Markus Sedmak (xsedmam00)
 * @author Jakub Glezl (xglezlj00)
 * @author Martin Viktor (xviktom00)
 */

#ifndef ERROR_H
#define ERROR_H

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/**
 * @enum ErrorType
 * @brief Enum of all error types.
 *
 * Contains: Lexical, Syntax, Semantic, Internal and Runtime error types
 */
typedef enum {
  ERR_LEXICAL = 1,  // Lexical analysis error
  ERR_SYNTAX = 2,   // Syntax analysis error
  ERR_SEM_UNDEFINED =
      3,  // Undefined function, variable, type, or missing @main
  ERR_SEM_REDEFINITION =
      4,             // Illegal redefinition of function, variable, or type
  ERR_SEM_CALL = 5,  // Wrong number / type of arguments or invalid @main params
  ERR_SEM_TYPE = 6,  // Type compatibility or type inference error
  ERR_SEM_IMMUTABLE =
      7,  // Attempt to write to an immutable variable or parameter
  ERR_SEM_OTHER =
      10,  // Other semantic errors (e.g., invalid return, zero range step)
  ERR_INTERNAL =
      99,  // Internal compiler error (e.g., memory allocation failure)
  RUNTIME_ERR_SEM = 40,  // Runtime semantic error (e.g., subStr out of bounds)
} ErrorType;

void raise_lexical_error(int line, const char* format, ...);
void raise_syntax_error(int line, int col, const char* format, ...);
void raise_semantic_error(int line, int error_code, const char* format, ...);

#endif  // ERROR_H