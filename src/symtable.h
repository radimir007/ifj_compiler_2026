/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file symtable.h
 * @brief Symtable structure definition
 * 
 * @author Radovan Psotný (xpsotnr00)
 */

#ifndef SYMTABLE_H
#define SYMTABLE_H

#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>

#define DEFAULT_TABLE_SIZE  31
#define DEFAULT_STEP_SIZE   2
#define RESIZE_THRESHOLD    0.6

typedef enum {
    OCCUPIED,
    DELETED,
    EMPTY
} State;

typedef enum {
    VAR,
    VAL,
    FUNCTION,
    EXTENSION_METHOD
} EntryType;

typedef enum {
    TYPE_INT,
    TYPE_DOUBLE,
    TYPE_STRING,
    TYPE_UNIT,
    TYPE_BOOL,
    TYPE_ANY,
    TYPE_FUNC,          // For LAMBDAS
    TYPE_UNINFERRED     // For 1. go-through, until function return type is not derived
} TypeKind;

typedef struct Type {
    TypeKind        kind;

    // Valid only for kind == TYPE_FUNC
    int             param_count;
    struct Type**   param_types;
    struct Type*    return_type;
} Type;

typedef struct Symbol Symbol;

typedef struct {
    int             param_count;
    Type**          param_types;
    char**          param_names; // Checking duplicate names
    Symbol**        param_symbols;
} ParamList;

typedef struct {
    Type*       return_type;
    bool        has_explicit_return_type;
    bool        is_main;
    int         list_count;
    ParamList*  param_lists;
    char*       codegen_label;
    Symbol*     receiver_symbol;    // NULL for regular functions
} FunctionInfo;

typedef struct Symbol {
    EntryType       entry_type;
    Type*           type;
    bool            is_declared;
    bool            is_mutable;
    char*           codegen_name;
    
    // Specific attributes for functions and extension methods
    FunctionInfo*   function_info;  // NULL for variables
    Type*           receiver_type;  // Only for extension method (otherwise NULL)
} Symbol;

typedef struct {
    char*       value;
    State       state;
    Symbol*     symbol;
} SymtableSlot;

typedef struct {
    size_t          size;
    size_t          occupied_slots;
    SymtableSlot*   slots;
} Symtable;


void init_symtable(Symtable* table);
bool symtable_append(Symtable* table, Symbol* symbol, char* name);
SymtableSlot* symtable_search(Symtable* table, char* value);
void symtable_dispose(Symtable* table);
void symtable_free(Symtable* table);

#endif