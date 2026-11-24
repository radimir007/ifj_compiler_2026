/**
 * Project: Implementace prekladace imperativniho jazyka IFJ26
 *
 * @file utils.h
 * @brief Header file for global helper functions.
 *
 * @author Radovan Psotny (xpsotnr00)
 * @author Markus Sedmak (xsedmam00)
 * @author Jakub Glezl (xglezlj00)
 * @author Martin Viktor (xviktom00)
 */

#ifndef UTILS_H
#define UTILS_H

#define ERR_LEXICAL 1  // Lexical analysis error
#define ERR_SYNTAX 2   // Syntax analysis error
#define ERR_SEM_UNDEFINED \
  3  // Undefined function, variable, type, or missing @main
#define ERR_SEM_REDEFINITION \
  4  // Illegal redefinition of function, variable, or type
#define ERR_SEM_CALL \
  5  // Wrong number / type of arguments or invalid @main params
#define ERR_SEM_TYPE 6  // Type compatibility or type inference error
#define ERR_SEM_IMMUTABLE \
  7  // Attempt to write to an immutable variable or parameter
#define ERR_SEM_OTHER \
  10  // Other semantic errors (e.g., invalid return, zero range step)
#define ERR_INTERNAL \
  99  // Internal compiler error (e.g., memory allocation failure)

#define RUNTIME_ERR_SEM \
  40  // Runtime semantic error (e.g., subStr out of bounds)

#include <stdio.h>
#include <stdlib.h>

/**
 * @brief Macro that prints a formatted error message to stderr and exits
 *
 * Uses C99 variadic macros (__VA_ARGS__) to pass any number of arguments
 * directly
 */
#define die(...)                      \
  do {                                \
    fprintf(stderr, "Fatal Error: "); \
    fprintf(stderr, __VA_ARGS__);     \
    fprintf(stderr, "\n");            \
    exit(EXIT_FAILURE);               \
  } while (0)

/**
 * @brief Macro to safely free memory and set the dangling pointer to NULL
 */
#define xfree(ptr)       \
  do {                   \
    if ((ptr) != NULL) { \
      free(ptr);         \
      (ptr) = NULL;      \
    }                    \
  } while (0)

/**
 * @brief Macro for internal compiler errors (exits with code 99)
 */
#define die_internal(...)                \
  do {                                   \
    fprintf(stderr, "Internal Error: "); \
    fprintf(stderr, __VA_ARGS__);        \
    fprintf(stderr, "\n");               \
    exit(ERR_INTERNAL);                  \
  } while (0)

/**
 * @brief Allocates memory safely, aborts the program if allocation fails
 *
 */
void *xmalloc(size_t size);

/**
 * @brief Reallocates memory safely, aborts the program if reallocation fails
 */
void *xrealloc(void *ptr, size_t size);

#endif