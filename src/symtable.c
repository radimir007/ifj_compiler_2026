/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 * 
 * @file symtable.c
 * @brief Functions above symtable structure
 * 
 * @author Radovan Psotný (xpsotnr00)
 */

#include "symtable.h"
#include "utils.h"
#include <stdbool.h>
#include <string.h>

static const size_t PRIMES[] = {
    31, 67, 127, 257, 509, 1021, 2053, 4093, 8191, 16381, 
    32749, 65521, 131071, 262139, 524287, 1048573, 2097143, 
    4194301, 8388593, 16777213, 33554393, 67108859
};
static const size_t PRIMES_COUNT = sizeof(PRIMES) / sizeof(PRIMES[0]);

static unsigned long DJB_hash(char *str) {
    unsigned long hash = 5381;
    int c;
    while ((c = *str++))
        hash = ((hash << 5) + hash) + c;
    return hash;
}

static void resize_table(Symtable* table) {
    size_t old_size = table->size;
    SymtableSlot* old_slots = table->slots;

    // Find closest higher prime
    for (int i = 0; i < PRIMES_COUNT - 1; i++) {
        if (table->size == PRIMES[i]) {
            table->size = PRIMES[i + 1];
            break;
        }
    }

    table->slots = (SymtableSlot*)xmalloc(sizeof(SymtableSlot) * table->size);

    for (int i = 0; i < table->size; i++) {
        table->slots[i].value = NULL;
        table->slots[i].symbol = NULL;
        table->slots[i].state = EMPTY;
    }
    table->occupied_slots = 0;

    // Rehash all existing entries
    for (size_t i = 0; i < old_size; i++) {
        if (old_slots[i].state == OCCUPIED) {
            symtable_append(table, old_slots[i].symbol, old_slots[i].value);
        }
    }

    // Free old slots
    free(old_slots);
}

static void type_free(Type* type) {
    if (type == NULL) {
        return;
    }

    // Different freeing process for functions
    if (type->kind == TYPE_FUNC) {
        if (type->param_types != NULL) {
            for (int i = 0; i < type->param_count; i++) {
                type_free(type->param_types[i]);
            }
            free(type->param_types);
        }
        type_free(type->return_type);
    }

    free(type);
}

static void function_info_free(FunctionInfo* info) {
    if (info == NULL) {
        return;
    }

    type_free(info->return_type);
    free(info->codegen_label);

    if (info->param_lists != NULL) {
        for (int i = 0; i < info->list_count; i++) {
            ParamList* list = &info->param_lists[i];
            for (int j = 0; j < list->param_count; j++) {
                if (list->param_types != NULL) {
                    type_free(list->param_types[j]);
                }
                if (list->param_names != NULL) {
                    free(list->param_names[j]);
                }
            }
            free(list->param_types);
            free(list->param_names);
        }
        free(info->param_lists);
    }

    free(info);
}

static void symbol_free(Symbol* symbol) {
    if (symbol == NULL) {
        return;
    }

    type_free(symbol->type);
    type_free(symbol->receiver_type);
    free(symbol->codegen_name);
    function_info_free(symbol->function_info);

    free(symbol);
}

void init_symtable(Symtable* table) {
    table->size = DEFAULT_TABLE_SIZE;
    table->slots = (SymtableSlot*)xmalloc(sizeof(SymtableSlot) * DEFAULT_TABLE_SIZE);
    table->occupied_slots = 0;

    // Initialize slots array
    for (int i = 0; i < DEFAULT_TABLE_SIZE; i++) {
        SymtableSlot* current_slot = &table->slots[i];
        current_slot->value = NULL;
        current_slot->symbol = NULL;
        current_slot->state = EMPTY;
    }
}

bool symtable_append(Symtable* table, Symbol* symbol, char* name) {
    // Check if table has to be expanded
    double occupied_space = (double)table->occupied_slots / table->size;
    if (occupied_space >= RESIZE_THRESHOLD) {
        resize_table(table);
    }

    unsigned long hash = DJB_hash(name);
    unsigned long index = hash % table->size;
    SymtableSlot* target_slot = &table->slots[index];

    while (target_slot->state == OCCUPIED) {
        // Check if there is redefinition of existing name
        if (strcmp(target_slot->value, name) == 0) {
            return false;
        }

        index = (index + DEFAULT_STEP_SIZE) % table->size;
        target_slot = &table->slots[index];
    }

    target_slot->value = name;
    target_slot->symbol = symbol;
    target_slot->state = OCCUPIED;

    table->occupied_slots++;

    return true;
}

SymtableSlot* symtable_search(Symtable *table, char *value) {
    unsigned long hash = DJB_hash(value);
    unsigned long index = hash % table->size;
    unsigned long start_index = index;

    while (table->slots[index].state != EMPTY) {
        if (table->slots[index].state == OCCUPIED && 
            strcmp(table->slots[index].value, value) == 0) {
            return &table->slots[index];
        }

        // Cycle through whole symtable
        index = (index + DEFAULT_STEP_SIZE) % table->size;
        if (index == start_index) {
            return NULL;
        }
    }

    return NULL;
}

void symtable_dispose(Symtable* table) {
    if (table == NULL) {
        return;
    }

    if (table->slots != NULL) {
        for (int i = 0; i < table->size; i++) {
            if (table->slots[i].state == OCCUPIED) {
                free(table->slots[i].value);
                symbol_free(table->slots[i].symbol);
            }
        }
        free(table->slots);
        table->slots = NULL;
    }

    table->size = 0;
    table->occupied_slots = 0;
}

void symtable_free(Symtable* table) {
    if (table == NULL) {
        return;
    }
    
    symtable_dispose(table);
    free(table);
}

int main() {
    Symtable* table = (Symtable*)xmalloc(sizeof(Symtable));
    init_symtable(table);
    return 0;
}