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