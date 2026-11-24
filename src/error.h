/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file error.h
 * @brief Header file for error handling helpers
 *
 * @author Radovan Psotný (xpsotnr00)
 * @author Markus Sedmák (xsedmam00)
 * @author Jakub Glézl (xglezlj00)
 */

#ifndef ERROR_H
#define ERROR_H

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

void raise_lexical_error(int line, const char* format, ...);
void raise_syntax_error(int line, int col, const char* format, ...);
void raise_semantic_error(int line, int error_code, const char* format, ...);

#endif  // ERROR_H