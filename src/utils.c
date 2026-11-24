/**
 * Project: Implementace prekladace imperativniho jazyka IFJ26
 *
 * @file utils.c
 * @brief Helper functions used by multiple parts of compiler.
 *
 * @author Radovan Psotny (xpsotnr00)
 * @author Markus Sedmak (xsedmam00)
 * @author Jakub Glezl (xglezlj00)
 * @author Martin Viktor (xviktom00)
 */

#include "utils.h"

/**
 * @brief Allocates memory safely, aborts the program if allocation fails
 *
 */
void *xmalloc(size_t size) {
  void *ptr = malloc(size);
  if (!ptr && size > 0) {
    die("Memory allocation failed (xmalloc for %zu bytes).", size);
  }
  return ptr;
}

/**
 * @brief Reallocates memory safely, aborts the program if reallocation fails
 */
void *xrealloc(void *ptr, size_t size) {
  void *new_ptr = realloc(ptr, size);
  if (!new_ptr && size > 0) {
    die("Memory reallocation failed (xrealloc for %zu bytes).", size);
  }
  return new_ptr;
}