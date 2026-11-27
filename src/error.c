/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file error.c
 * @brief Implementation of error handling helpers
 *
 * @author Radovan Psotny (xpsotnr00)
 * @author Markus Sedmak (xsedmam00)
 * @author Jakub Glezl (xglezlj00)
 * @author Martin Viktor (xviktom00)
 */

#include "error.h"

void raise_lexical_error(int line, const char* format, ...) {
  fprintf(stderr, "Lexical error (Line %d): ", line);
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fprintf(stderr, "\n");

  exit(ERR_LEXICAL);
}

void raise_syntax_error(int line, int col, const char* format, ...) {
  fprintf(stderr, "Syntax error (Line %d, Col %d): ", line, col);
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fprintf(stderr, "\n");

  exit(ERR_SYNTAX);
}

void raise_semantic_error(int line, int error_code, const char* format, ...) {
  fprintf(stderr, "Semantic error (Line %d): ", line);
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fprintf(stderr, "\n");

  exit(error_code);
}