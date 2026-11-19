#ifndef UTILS_H
#define UTILS_H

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
    exit(99);                            \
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