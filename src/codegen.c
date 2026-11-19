/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file codegen.c
 * @brief IFJcode26 intermediate code generator from decorated AST.
 *
 * @author Martin Viktor (xviktom00)
 */

#include "codegen.h"
#include "utils.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Dynamically growing character buffer for emitting IFJcode26 instructions.
 */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} CodeBuffer;

/**
 * @brief Fallback mapping from source variable name or undecorated AST node to LF@ name.
 */
typedef struct {
    const ASTNode *decl_node;
    char *source_name;
    char *codegen_name;
} FallbackVarEntry;

/**
 * @brief Generator context holding global output state and current function frame state.
 */
typedef struct {
    CodeBuffer out_buf;
    CodeBuffer lambdas_buf;
    CodeBuffer body_buf;

    int label_counter;
    int lambda_counter;
    int interp_var_counter;

    // Per-function state (saved/restored when emitting nested lambdas)
    const char *current_func_label;
    bool current_return_is_unit;
    int temp_counter;

    char **local_vars;
    int local_var_count;
    int local_var_cap;

    FallbackVarEntry *fallback_vars;
    int fallback_count;
    int fallback_cap;
} CodegenContext;

/**
 * @brief Saved per-function state for reentrant lambda function generation.
 */
typedef struct {
    CodeBuffer body_buf;
    const char *current_func_label;
    bool current_return_is_unit;
    int temp_counter;
    char **local_vars;
    int local_var_count;
    int local_var_cap;
    FallbackVarEntry *fallback_vars;
    int fallback_count;
    int fallback_cap;
} SavedFuncState;

/**
 * @brief Duplicates a NUL-terminated string in C11 without POSIX extensions.
 */
static char *cg_strdup(const char *src) {
    if (src == NULL) {
        return NULL;
    }
    size_t len = strlen(src) + 1;
    char *copy = (char *)xmalloc(len);
    memcpy(copy, src, len);
    return copy;
}

/**
 * @brief Initializes a dynamic code buffer.
 */
static void buf_init(CodeBuffer *buf) {
    buf->cap = 1024;
    buf->len = 0;
    buf->data = (char *)xmalloc(buf->cap);
    buf->data[0] = '\0';
}

/**
 * @brief Frees a dynamic code buffer.
 */
static void buf_free(CodeBuffer *buf) {
    xfree(buf->data);
    buf->len = 0;
    buf->cap = 0;
}

/**
 * @brief Appends formatted text to a specific CodeBuffer.
 */
static void buf_printf(CodeBuffer *buf, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int needed = vsnprintf(NULL, 0, fmt, args);
    va_end(args);

    if (needed < 0) {
        die_internal("vsnprintf failed during code generation.");
    }

    size_t req = buf->len + (size_t)needed + 1;
    if (req > buf->cap) {
        while (buf->cap < req) {
            buf->cap *= 2;
        }
        buf->data = (char *)xrealloc(buf->data, buf->cap);
    }

    va_start(args, fmt);
    vsnprintf(buf->data + buf->len, (size_t)needed + 1, fmt, args);
    va_end(args);
    buf->len += (size_t)needed;
}

/**
 * @brief Appends formatted text (typically a single instruction line) to the active function body buffer.
 */
static void emit(CodegenContext *ctx, const char *fmt, ...) {
    CodeBuffer *buf = &ctx->body_buf;
    va_list args;
    va_start(args, fmt);
    int needed = vsnprintf(NULL, 0, fmt, args);
    va_end(args);

    if (needed < 0) {
        die_internal("vsnprintf failed while emitting instruction.");
    }

    size_t req = buf->len + (size_t)needed + 1;
    if (req > buf->cap) {
        while (buf->cap < req) {
            buf->cap *= 2;
        }
        buf->data = (char *)xrealloc(buf->data, buf->cap);
    }

    va_start(args, fmt);
    vsnprintf(buf->data + buf->len, (size_t)needed + 1, fmt, args);
    va_end(args);
    buf->len += (size_t)needed;
}

/**
 * @brief Allocates a unique label name on the heap.
 */
static char *alloc_label(CodegenContext *ctx, const char *prefix) {
    int id = ctx->label_counter++;
    int len = snprintf(NULL, 0, "%s$%d", prefix, id);
    char *lbl = (char *)xmalloc((size_t)len + 1);
    snprintf(lbl, (size_t)len + 1, "%s$%d", prefix, id);
    return lbl;
}

/**
 * @brief Allocates a fresh temporary operand "LF@$tmp<id>" for the current frame.
 */
static char *alloc_temp(CodegenContext *ctx) {
    int id = ctx->temp_counter++;
    int len = snprintf(NULL, 0, "LF@$tmp%d", id);
    char *tmp = (char *)xmalloc((size_t)len + 1);
    snprintf(tmp, (size_t)len + 1, "LF@$tmp%d", id);
    return tmp;
}

/**
 * @brief Formats an arbitrary "LF@<name>" operand on the heap.
 */
static char *make_lf_operand(const char *codegen_name) {
    int len = snprintf(NULL, 0, "LF@%s", codegen_name);
    char *op = (char *)xmalloc((size_t)len + 1);
    snprintf(op, (size_t)len + 1, "LF@%s", codegen_name);
    return op;
}

/**
 * @brief Registers a variable codegen_name in the current function's hoisted DEFVAR list.
 */
static void register_local_var(CodegenContext *ctx, const char *codegen_name) {
    if (codegen_name == NULL) {
        return;
    }
    for (int i = 0; i < ctx->local_var_count; i++) {
        if (strcmp(ctx->local_vars[i], codegen_name) == 0) {
            return;
        }
    }
    if (ctx->local_var_count >= ctx->local_var_cap) {
        ctx->local_var_cap = (ctx->local_var_cap == 0) ? 16 : ctx->local_var_cap * 2;
        ctx->local_vars = (char **)xrealloc(ctx->local_vars, sizeof(char *) * (size_t)ctx->local_var_cap);
    }
    ctx->local_vars[ctx->local_var_count++] = cg_strdup(codegen_name);
}

/**
 * @brief Records or updates a fallback variable mapping for the current function.
 */
static void add_fallback_var(CodegenContext *ctx, const ASTNode *decl_node,
                             const char *source_name, const char *codegen_name) {
    if (ctx->fallback_count >= ctx->fallback_cap) {
        ctx->fallback_cap = (ctx->fallback_cap == 0) ? 16 : ctx->fallback_cap * 2;
        ctx->fallback_vars = (FallbackVarEntry *)xrealloc(
            ctx->fallback_vars, sizeof(FallbackVarEntry) * (size_t)ctx->fallback_cap);
    }
    ctx->fallback_vars[ctx->fallback_count].decl_node = decl_node;
    ctx->fallback_vars[ctx->fallback_count].source_name = cg_strdup(source_name);
    ctx->fallback_vars[ctx->fallback_count].codegen_name = cg_strdup(codegen_name);
    ctx->fallback_count++;
}

/**
 * @brief Looks up a fallback codegen_name for a specific AST_VAR_DECL node.
 */
static const char *find_fallback_by_node(const CodegenContext *ctx, const ASTNode *decl_node) {
    for (int i = 0; i < ctx->fallback_count; i++) {
        if (ctx->fallback_vars[i].decl_node == decl_node) {
            return ctx->fallback_vars[i].codegen_name;
        }
    }
    return NULL;
}

/**
 * @brief Looks up the most recent fallback codegen_name for a source variable name.
 */
static const char *find_fallback_by_name(const CodegenContext *ctx, const char *source_name) {
    if (source_name == NULL) {
        return NULL;
    }
    for (int i = ctx->fallback_count - 1; i >= 0; i--) {
        if (ctx->fallback_vars[i].source_name != NULL &&
            strcmp(ctx->fallback_vars[i].source_name, source_name) == 0) {
            return ctx->fallback_vars[i].codegen_name;
        }
    }
    return NULL;
}

/**
 * @brief Frees all per-function local variable tracking arrays.
 */
static void free_func_var_tables(CodegenContext *ctx) {
    for (int i = 0; i < ctx->local_var_count; i++) {
        xfree(ctx->local_vars[i]);
    }
    xfree(ctx->local_vars);
    ctx->local_var_count = 0;
    ctx->local_var_cap = 0;

    for (int i = 0; i < ctx->fallback_count; i++) {
        xfree(ctx->fallback_vars[i].source_name);
        xfree(ctx->fallback_vars[i].codegen_name);
    }
    xfree(ctx->fallback_vars);
    ctx->fallback_count = 0;
    ctx->fallback_cap = 0;
}

/**
 * @brief Saves the active function codegen state before generating a nested lambda function.
 */
static SavedFuncState save_func_state(CodegenContext *ctx) {
    SavedFuncState saved = {
        .body_buf = ctx->body_buf,
        .current_func_label = ctx->current_func_label,
        .current_return_is_unit = ctx->current_return_is_unit,
        .temp_counter = ctx->temp_counter,
        .local_vars = ctx->local_vars,
        .local_var_count = ctx->local_var_count,
        .local_var_cap = ctx->local_var_cap,
        .fallback_vars = ctx->fallback_vars,
        .fallback_count = ctx->fallback_count,
        .fallback_cap = ctx->fallback_cap,
    };
    buf_init(&ctx->body_buf);
    ctx->temp_counter = 0;
    ctx->local_vars = NULL;
    ctx->local_var_count = 0;
    ctx->local_var_cap = 0;
    ctx->fallback_vars = NULL;
    ctx->fallback_count = 0;
    ctx->fallback_cap = 0;
    return saved;
}

/**
 * @brief Restores the outer function codegen state after emitting a nested lambda function.
 */
static void restore_func_state(CodegenContext *ctx, SavedFuncState saved) {
    free_func_var_tables(ctx);
    buf_free(&ctx->body_buf);
    ctx->body_buf = saved.body_buf;
    ctx->current_func_label = saved.current_func_label;
    ctx->current_return_is_unit = saved.current_return_is_unit;
    ctx->temp_counter = saved.temp_counter;
    ctx->local_vars = saved.local_vars;
    ctx->local_var_count = saved.local_var_count;
    ctx->local_var_cap = saved.local_var_cap;
    ctx->fallback_vars = saved.fallback_vars;
    ctx->fallback_count = saved.fallback_count;
    ctx->fallback_cap = saved.fallback_cap;
}

/**
 * @brief Recursively collects all local variables declared in a function body (excluding lambdas).
 *
 * Pre-collecting variable declarations allows emitting every DEFVAR once at function entry
 * so loops and nested scopes never execute DEFVAR more than once in the same frame.
 */
static void collect_local_vars(CodegenContext *ctx, const ASTNode *node) {
    if (node == NULL) {
        return;
    }

    switch (node->kind) {
        case AST_BLOCK:
            for (int i = 0; i < node->data.block.count; i++) {
                collect_local_vars(ctx, node->data.block.items[i]);
            }
            break;

        case AST_VAR_DECL: {
            const char *cg_name = (node->symbol != NULL) ? node->symbol->codegen_name : NULL;
            if (cg_name == NULL) {
                cg_name = find_fallback_by_node(ctx, node);
                if (cg_name == NULL) {
                    int id = ctx->interp_var_counter++;
                    int len = snprintf(NULL, 0, "$blk_%s$%d", node->data.var_decl.name, id);
                    char *gen = (char *)xmalloc((size_t)len + 1);
                    snprintf(gen, (size_t)len + 1, "$blk_%s$%d", node->data.var_decl.name, id);
                    add_fallback_var(ctx, node, node->data.var_decl.name, gen);
                    register_local_var(ctx, gen);
                    xfree(gen);
                }
            } else {
                register_local_var(ctx, cg_name);
            }
            collect_local_vars(ctx, node->data.var_decl.init_expr);
            break;
        }

        case AST_ASSIGN:
            collect_local_vars(ctx, node->data.assign.value_expr);
            break;

        case AST_IF:
            collect_local_vars(ctx, node->data.if_stmt.condition);
            collect_local_vars(ctx, node->data.if_stmt.then_branch);
            collect_local_vars(ctx, node->data.if_stmt.else_branch);
            break;

        case AST_WHILE:
            collect_local_vars(ctx, node->data.while_stmt.condition);
            collect_local_vars(ctx, node->data.while_stmt.body);
            break;

        case AST_RETURN:
            collect_local_vars(ctx, node->data.ret_stmt.expr);
            break;

        case AST_CALL:
        case AST_METHOD_CALL:
            collect_local_vars(ctx, node->data.call.receiver);
            for (int i = 0; i < node->data.call.call_list_count; i++) {
                for (int j = 0; j < node->data.call.arg_lists[i].arg_count; j++) {
                    collect_local_vars(ctx, node->data.call.arg_lists[i].args[j]);
                }
            }
            break;

        case AST_INTERP_STR:
            for (int i = 0; i < node->data.interp_str.part_count; i++) {
                collect_local_vars(ctx, node->data.interp_str.parts[i]);
            }
            break;

        case AST_BIN_OP:
            collect_local_vars(ctx, node->data.bin_op.left);
            collect_local_vars(ctx, node->data.bin_op.right);
            break;

        case AST_UNARY_OP:
            collect_local_vars(ctx, node->data.unary_op.operand);
            break;

        case AST_LAMBDA:
            // Do not descend into lambdas: each lambda has its own LF frame
            break;

        default:
            break;
    }
}

/**
 * @brief Escapes a raw C string into an IFJcode26 "string@..." literal operand.
 */
static char *format_string_literal(const char *str) {
    if (str == NULL) {
        return cg_strdup("string@");
    }

    CodeBuffer buf;
    buf_init(&buf);
    buf_printf(&buf, "string@");

    for (const unsigned char *p = (const unsigned char *)str; *p != '\0'; p++) {
        unsigned char c = *p;
        if (c <= 32 || c == '#' || c == '\\' || c >= 127) {
            buf_printf(&buf, "\\%03u", (unsigned int)c);
        } else {
            buf_printf(&buf, "%c", (char)c);
        }
    }

    return buf.data;
}

/**
 * @brief Formats a non-string/string AST_LITERAL into an IFJcode26 constant operand.
 */
static char *format_literal_node(const ASTNode *node) {
    switch (node->data.literal.lit_type) {
        case TYPE_INT: {
            int len = snprintf(NULL, 0, "int@%lld", node->data.literal.val.int_val);
            char *res = (char *)xmalloc((size_t)len + 1);
            snprintf(res, (size_t)len + 1, "int@%lld", node->data.literal.val.int_val);
            return res;
        }
        case TYPE_DOUBLE: {
            int len = snprintf(NULL, 0, "float@%a", node->data.literal.val.double_val);
            char *res = (char *)xmalloc((size_t)len + 1);
            snprintf(res, (size_t)len + 1, "float@%a", node->data.literal.val.double_val);
            return res;
        }
        case TYPE_BOOL:
            return cg_strdup(node->data.literal.val.bool_val ? "bool@true" : "bool@false");
        case TYPE_STRING:
            return format_string_literal(node->data.literal.val.str_val);
        case TYPE_UNIT:
        default:
            return cg_strdup("nil@nil");
    }
}

/**
 * @brief Resolves a variable declaration AST node to its LF@ codegen name.
 */
static const char *resolve_decl_codegen_name(const CodegenContext *ctx, const ASTNode *decl_node) {
    if (decl_node->symbol != NULL && decl_node->symbol->codegen_name != NULL) {
        return decl_node->symbol->codegen_name;
    }
    return find_fallback_by_node(ctx, decl_node);
}

/**
 * @brief Resolves an identifier or assignment target to its LF@ codegen name.
 */
static const char *resolve_var_codegen_name(const CodegenContext *ctx, const Symbol *sym, const char *name) {
    if (sym != NULL && sym->codegen_name != NULL) {
        return sym->codegen_name;
    }
    const char *fallback = find_fallback_by_name(ctx, name);
    if (fallback != NULL) {
        return fallback;
    }
    return name;
}

// Forward declarations for mutually recursive AST emission
static char *gen_expr(CodegenContext *ctx, ASTNode *node);
static void gen_stmt(CodegenContext *ctx, ASTNode *stmt);
static char *gen_block_value(CodegenContext *ctx, ASTNode *block, bool for_return, bool is_unit_ret);
static void gen_function_impl(CodegenContext *ctx, const char *label, const ParamList *param_lists,
                              int list_count, Symbol *receiver_symbol, ASTNode *body,
                              bool is_unit_ret, CodeBuffer *target_buf);

/**
 * @brief Emits the IFJ26 runtime built-in function implementations as IFJcode26 subroutines.
 */
static void emit_builtins(CodeBuffer *out) {
    // print(value: Any): Unit
    buf_printf(out,
        "\n# Built-in: print\n"
        "LABEL fn$print\n"
        "PUSHFRAME\n"
        "DEFVAR LF@$t\n"
        "TYPE LF@$t LF@$arg0\n"
        "JUMPIFEQ fn$print$unit LF@$t string@nil\n"
        "WRITE LF@$arg0\n"
        "JUMP fn$print$done\n"
        "LABEL fn$print$unit\n"
        "WRITE string@()\n"
        "LABEL fn$print$done\n"
        "MOVE GF@$retval nil@nil\n"
        "POPFRAME\n"
        "RETURN\n");

    // readLine(): String
    buf_printf(out,
        "\n# Built-in: readLine\n"
        "LABEL fn$readLine\n"
        "PUSHFRAME\n"
        "READ GF@$retval string\n"
        "POPFRAME\n"
        "RETURN\n");

    // readInt(): Int
    buf_printf(out,
        "\n# Built-in: readInt\n"
        "LABEL fn$readInt\n"
        "PUSHFRAME\n"
        "READ GF@$retval int\n"
        "POPFRAME\n"
        "RETURN\n");

    // readDouble(): Double
    buf_printf(out,
        "\n# Built-in: readDouble\n"
        "LABEL fn$readDouble\n"
        "PUSHFRAME\n"
        "READ GF@$retval float\n"
        "POPFRAME\n"
        "RETURN\n");

    // readBoolean(): Boolean
    buf_printf(out,
        "\n# Built-in: readBoolean\n"
        "LABEL fn$readBoolean\n"
        "PUSHFRAME\n"
        "READ GF@$retval bool\n"
        "POPFRAME\n"
        "RETURN\n");

    // toStr(value: Any): String
    buf_printf(out,
        "\n# Built-in: toStr\n"
        "LABEL fn$toStr\n"
        "PUSHFRAME\n"
        "DEFVAR LF@$t\n"
        "TYPE LF@$t LF@$arg0\n"
        "JUMPIFEQ fn$toStr$str LF@$t string@string\n"
        "JUMPIFEQ fn$toStr$int LF@$t string@int\n"
        "JUMPIFEQ fn$toStr$flt LF@$t string@float\n"
        "JUMPIFEQ fn$toStr$bool LF@$t string@bool\n"
        "MOVE GF@$retval string@()\n"
        "JUMP fn$toStr$done\n"
        "LABEL fn$toStr$str\n"
        "MOVE GF@$retval LF@$arg0\n"
        "JUMP fn$toStr$done\n"
        "LABEL fn$toStr$int\n"
        "INT2STR GF@$retval LF@$arg0\n"
        "JUMP fn$toStr$done\n"
        "LABEL fn$toStr$flt\n"
        "FLOAT2STR GF@$retval LF@$arg0\n"
        "JUMP fn$toStr$done\n"
        "LABEL fn$toStr$bool\n"
        "JUMPIFEQ fn$toStr$btrue LF@$arg0 bool@true\n"
        "MOVE GF@$retval string@false\n"
        "JUMP fn$toStr$done\n"
        "LABEL fn$toStr$btrue\n"
        "MOVE GF@$retval string@true\n"
        "LABEL fn$toStr$done\n"
        "POPFRAME\n"
        "RETURN\n");

    // toInt(value: Double): Int
    buf_printf(out,
        "\n# Built-in: toInt\n"
        "LABEL fn$toInt\n"
        "PUSHFRAME\n"
        "DEFVAR LF@$t\n"
        "TYPE LF@$t LF@$arg0\n"
        "JUMPIFEQ fn$toInt$int LF@$t string@int\n"
        "FLOAT2INT GF@$retval LF@$arg0\n"
        "JUMP fn$toInt$done\n"
        "LABEL fn$toInt$int\n"
        "MOVE GF@$retval LF@$arg0\n"
        "LABEL fn$toInt$done\n"
        "POPFRAME\n"
        "RETURN\n");

    // strLength(value: String): Int
    buf_printf(out,
        "\n# Built-in: strLength\n"
        "LABEL fn$strLength\n"
        "PUSHFRAME\n"
        "STRLEN GF@$retval LF@$arg0\n"
        "POPFRAME\n"
        "RETURN\n");

    // subStr(value: String, start: Int, end: Int): String
    buf_printf(out,
        "\n# Built-in: subStr\n"
        "LABEL fn$subStr\n"
        "PUSHFRAME\n"
        "DEFVAR LF@$len\n"
        "DEFVAR LF@$cond\n"
        "DEFVAR LF@$idx\n"
        "DEFVAR LF@$ch\n"
        "STRLEN LF@$len LF@$arg0\n"
        "LT LF@$cond LF@$arg1 int@0\n"
        "JUMPIFEQ fn$subStr$err LF@$cond bool@true\n"
        "LT LF@$cond LF@$arg2 int@0\n"
        "JUMPIFEQ fn$subStr$err LF@$cond bool@true\n"
        "GT LF@$cond LF@$arg1 LF@$arg2\n"
        "JUMPIFEQ fn$subStr$err LF@$cond bool@true\n"
        "LT LF@$cond LF@$arg1 LF@$len\n"
        "JUMPIFEQ fn$subStr$err LF@$cond bool@false\n"
        "GT LF@$cond LF@$arg2 LF@$len\n"
        "JUMPIFEQ fn$subStr$err LF@$cond bool@true\n"
        "MOVE GF@$retval string@\n"
        "MOVE LF@$idx LF@$arg1\n"
        "LABEL fn$subStr$loop\n"
        "LT LF@$cond LF@$idx LF@$arg2\n"
        "JUMPIFEQ fn$subStr$done LF@$cond bool@false\n"
        "GETCHAR LF@$ch LF@$arg0 LF@$idx\n"
        "CONCAT GF@$retval GF@$retval LF@$ch\n"
        "ADD LF@$idx LF@$idx int@1\n"
        "JUMP fn$subStr$loop\n"
        "LABEL fn$subStr$err\n"
        "EXIT int@40\n"
        "LABEL fn$subStr$done\n"
        "POPFRAME\n"
        "RETURN\n");

    // ord(value: String, index: Int): Int
    buf_printf(out,
        "\n# Built-in: ord\n"
        "LABEL fn$ord\n"
        "PUSHFRAME\n"
        "DEFVAR LF@$len\n"
        "DEFVAR LF@$cond\n"
        "STRLEN LF@$len LF@$arg0\n"
        "LT LF@$cond LF@$arg1 int@0\n"
        "JUMPIFEQ fn$ord$out LF@$cond bool@true\n"
        "LT LF@$cond LF@$arg1 LF@$len\n"
        "JUMPIFEQ fn$ord$out LF@$cond bool@false\n"
        "STRI2INT GF@$retval LF@$arg0 LF@$arg1\n"
        "JUMP fn$ord$done\n"
        "LABEL fn$ord$out\n"
        "MOVE GF@$retval int@-1\n"
        "LABEL fn$ord$done\n"
        "POPFRAME\n"
        "RETURN\n");

    // chr(code: Int): String
    buf_printf(out,
        "\n# Built-in: chr\n"
        "LABEL fn$chr\n"
        "PUSHFRAME\n"
        "INT2CHAR GF@$retval LF@$arg0\n"
        "POPFRAME\n"
        "RETURN\n");
}

/**
 * @brief Evaluates all arguments across arg_lists[start_list..end_list-1] left-to-right,
 * sets up a new TF with optional receiver in TF@$arg0, invokes CALL, and stores result.
 */
static char *emit_call_lists(CodegenContext *ctx, const char *target_operand,
                             const ArgList *arg_lists, int start_list, int end_list,
                             const char *receiver_op) {
    int total_args = (receiver_op != NULL) ? 1 : 0;
    for (int i = start_list; i < end_list; i++) {
        total_args += arg_lists[i].arg_count;
    }

    char **evaluated_args = NULL;
    if (total_args > 0) {
        evaluated_args = (char **)xmalloc(sizeof(char *) * (size_t)total_args);
        int idx = 0;
        if (receiver_op != NULL) {
            evaluated_args[idx++] = cg_strdup(receiver_op);
        }
        for (int i = start_list; i < end_list; i++) {
            for (int j = 0; j < arg_lists[i].arg_count; j++) {
                evaluated_args[idx++] = gen_expr(ctx, arg_lists[i].args[j]);
            }
        }
    }

    emit(ctx, "CREATEFRAME\n");
    for (int i = 0; i < total_args; i++) {
        emit(ctx, "DEFVAR TF@$arg%d\n", i);
        emit(ctx, "MOVE TF@$arg%d %s\n", i, evaluated_args[i]);
        xfree(evaluated_args[i]);
    }
    xfree(evaluated_args);

    emit(ctx, "CALL %s\n", target_operand);

    char *res = alloc_temp(ctx);
    emit(ctx, "MOVE %s GF@$retval\n", res);
    return res;
}

/**
 * @brief Generates IFJcode26 for a binary operator expression (left-to-right + short-circuit).
 */
static char *gen_bin_op(CodegenContext *ctx, ASTNode *node) {
    OperatorKind op = node->data.bin_op.op;

    if (op == OP_AND || op == OP_OR) {
        char *res = alloc_temp(ctx);
        char *lbl_end = alloc_label(ctx, "logic_end");
        const char *short_val = (op == OP_AND) ? "bool@false" : "bool@true";

        char *left = gen_expr(ctx, node->data.bin_op.left);
        emit(ctx, "MOVE %s %s\n", res, left);
        xfree(left);

        emit(ctx, "JUMPIFEQ %s %s %s\n", lbl_end, res, short_val);

        char *right = gen_expr(ctx, node->data.bin_op.right);
        emit(ctx, "MOVE %s %s\n", res, right);
        xfree(right);

        emit(ctx, "LABEL %s\n", lbl_end);
        xfree(lbl_end);
        return res;
    }

    char *left = gen_expr(ctx, node->data.bin_op.left);
    char *right = gen_expr(ctx, node->data.bin_op.right);
    char *res = alloc_temp(ctx);

    switch (op) {
        case OP_ADD:
            if (node->inferred_type != NULL && node->inferred_type->kind == TYPE_STRING) {
                emit(ctx, "CONCAT %s %s %s\n", res, left, right);
            } else {
                emit(ctx, "ADD %s %s %s\n", res, left, right);
            }
            break;

        case OP_SUB:
            emit(ctx, "SUB %s %s %s\n", res, left, right);
            break;

        case OP_MUL:
            emit(ctx, "MUL %s %s %s\n", res, left, right);
            break;

        case OP_DIV:
            if (node->inferred_type != NULL && node->inferred_type->kind == TYPE_DOUBLE) {
                emit(ctx, "DIV %s %s %s\n", res, left, right);
            } else {
                // IFJ26 Int '/' rounds toward zero, while IDIV rounds toward -inf
                char *lbl_done = alloc_label(ctx, "idiv_done");
                char *tmp_cond = alloc_temp(ctx);
                char *tmp_prod = alloc_temp(ctx);

                emit(ctx, "IDIV %s %s %s\n", res, left, right);
                emit(ctx, "LT %s %s int@0\n", tmp_cond, res);
                emit(ctx, "JUMPIFEQ %s %s bool@false\n", lbl_done, tmp_cond);
                emit(ctx, "MUL %s %s %s\n", tmp_prod, res, right);
                emit(ctx, "JUMPIFEQ %s %s %s\n", lbl_done, tmp_prod, left);
                emit(ctx, "ADD %s %s int@1\n", res, res);
                emit(ctx, "LABEL %s\n", lbl_done);

                xfree(lbl_done);
                xfree(tmp_cond);
                xfree(tmp_prod);
            }
            break;

        case OP_EQ:
            emit(ctx, "EQ %s %s %s\n", res, left, right);
            break;

        case OP_NEQ:
            emit(ctx, "EQ %s %s %s\n", res, left, right);
            emit(ctx, "NOT %s %s\n", res, res);
            break;

        case OP_LT:
            emit(ctx, "LT %s %s %s\n", res, left, right);
            break;

        case OP_GT:
            emit(ctx, "GT %s %s %s\n", res, left, right);
            break;

        case OP_LTE:
            emit(ctx, "GT %s %s %s\n", res, left, right);
            emit(ctx, "NOT %s %s\n", res, res);
            break;

        case OP_GTE:
            emit(ctx, "LT %s %s %s\n", res, left, right);
            emit(ctx, "NOT %s %s\n", res, res);
            break;

        default:
            break;
    }

    xfree(left);
    xfree(right);
    return res;
}

/**
 * @brief Generates IFJcode26 for an expression AST node and returns its operand string.
 *
 * Caller owns the returned heap-allocated operand string (e.g. "LF@$tmp0", "int@5").
 */
static char *gen_expr(CodegenContext *ctx, ASTNode *node) {
    if (node == NULL) {
        return cg_strdup("nil@nil");
    }

    char *res = NULL;

    switch (node->kind) {
        case AST_LITERAL:
            res = format_literal_node(node);
            break;

        case AST_IDENT: {
            const Symbol *sym = node->symbol;
            if (sym != NULL && sym->entry_type == FUNCTION) {
                const FunctionInfo *info = sym->function_info;
                char *label_copy = NULL;
                if (info->codegen_label != NULL) {
                    label_copy = cg_strdup(info->codegen_label);
                } else {
                    int len = snprintf(NULL, 0, "fn$%s", node->data.ident.name);
                    label_copy = (char *)xmalloc((size_t)len + 1);
                    snprintf(label_copy, (size_t)len + 1, "fn$%s", node->data.ident.name);
                }

                if (info->list_count == 0) {
                    // Parameterless function call (PARAMLISTS)
                    res = emit_call_lists(ctx, label_copy, NULL, 0, 0, NULL);
                } else {
                    // First-class function value reference (LAMBDAS)
                    res = format_string_literal(label_copy);
                }
                xfree(label_copy);
            } else {
                const char *cg_name = resolve_var_codegen_name(ctx, sym, node->data.ident.name);
                res = make_lf_operand(cg_name);
            }
            break;
        }

        case AST_UNARY_OP: {
            char *operand = gen_expr(ctx, node->data.unary_op.operand);
            res = alloc_temp(ctx);
            if (node->data.unary_op.op == OP_NEG) {
                if (node->inferred_type != NULL && node->inferred_type->kind == TYPE_DOUBLE) {
                    emit(ctx, "SUB %s float@0x0p+0 %s\n", res, operand);
                } else {
                    emit(ctx, "SUB %s int@0 %s\n", res, operand);
                }
            } else {
                emit(ctx, "NOT %s %s\n", res, operand);
            }
            xfree(operand);
            break;
        }

        case AST_BIN_OP:
            res = gen_bin_op(ctx, node);
            break;

        case AST_INTERP_STR: {
            res = alloc_temp(ctx);
            emit(ctx, "MOVE %s string@\n", res);

            for (int i = 0; i < node->data.interp_str.part_count; i++) {
                ASTNode *part = node->data.interp_str.parts[i];
                if (part->kind == AST_LITERAL && part->data.literal.lit_type == TYPE_STRING) {
                    char *lit_op = gen_expr(ctx, part);
                    emit(ctx, "CONCAT %s %s %s\n", res, res, lit_op);
                    xfree(lit_op);
                } else {
                    char *val_op = (part->kind == AST_BLOCK)
                                       ? gen_block_value(ctx, part, false, false)
                                       : gen_expr(ctx, part);
                    emit(ctx, "CREATEFRAME\n");
                    emit(ctx, "DEFVAR TF@$arg0\n");
                    emit(ctx, "MOVE TF@$arg0 %s\n", val_op);
                    emit(ctx, "CALL fn$toStr\n");
                    emit(ctx, "CONCAT %s %s GF@$retval\n", res, res);
                    xfree(val_op);
                }
            }
            break;
        }

        case AST_CALL: {
            const Symbol *sym = node->symbol;
            if (sym != NULL && sym->entry_type == FUNCTION) {
                const FunctionInfo *info = sym->function_info;
                char *label_copy = NULL;
                if (info->codegen_label != NULL) {
                    label_copy = cg_strdup(info->codegen_label);
                } else {
                    int len = snprintf(NULL, 0, "fn$%s", node->data.call.callee_name);
                    label_copy = (char *)xmalloc((size_t)len + 1);
                    snprintf(label_copy, (size_t)len + 1, "fn$%s", node->data.call.callee_name);
                }

                res = emit_call_lists(ctx, label_copy, node->data.call.arg_lists,
                                      0, info->list_count, NULL);
                xfree(label_copy);

                // Support chained calls when a function returns a lambda: make()(arg1)(arg2)
                for (int i = info->list_count; i < node->data.call.call_list_count; i++) {
                    char *next_res = emit_call_lists(ctx, res, node->data.call.arg_lists, i, i + 1, NULL);
                    xfree(res);
                    res = next_res;
                }
            } else {
                // Calling a variable containing a lambda/function reference
                const char *cg_name = resolve_var_codegen_name(ctx, sym, node->data.call.callee_name);
                res = make_lf_operand(cg_name);

                for (int i = 0; i < node->data.call.call_list_count; i++) {
                    char *next_res = emit_call_lists(ctx, res, node->data.call.arg_lists, i, i + 1, NULL);
                    xfree(res);
                    res = next_res;
                }
            }
            break;
        }

        case AST_METHOD_CALL: {
            const Symbol *sym = node->symbol;
            const FunctionInfo *info = (sym != NULL) ? sym->function_info : NULL;
            char *recv_op = gen_expr(ctx, node->data.call.receiver);

            int fn_lists = (info != NULL) ? info->list_count : node->data.call.call_list_count;
            const char *label = (info != NULL && info->codegen_label != NULL)
                                    ? info->codegen_label
                                    : node->data.call.callee_name;

            res = emit_call_lists(ctx, label, node->data.call.arg_lists, 0, fn_lists, recv_op);
            xfree(recv_op);

            for (int i = fn_lists; i < node->data.call.call_list_count; i++) {
                char *next_res = emit_call_lists(ctx, res, node->data.call.arg_lists, i, i + 1, NULL);
                xfree(res);
                res = next_res;
            }
            break;
        }

        case AST_LAMBDA: {
            int lam_id = ctx->lambda_counter++;
            int len = snprintf(NULL, 0, "lambda$%d", lam_id);
            char *lam_label = (char *)xmalloc((size_t)len + 1);
            snprintf(lam_label, (size_t)len + 1, "lambda$%d", lam_id);

            ParamList single_list = node->data.lambda.params;
            gen_function_impl(ctx, lam_label, &single_list, 1, NULL,
                              node->data.lambda.body, false, &ctx->lambdas_buf);

            res = format_string_literal(lam_label);
            xfree(lam_label);
            break;
        }

        case AST_BLOCK:
            res = gen_block_value(ctx, node, false, false);
            break;

        default:
            res = cg_strdup("nil@nil");
            break;
    }

    if (node->needs_int2float) {
        char *conv_tmp = alloc_temp(ctx);
        emit(ctx, "INT2FLOAT %s %s\n", conv_tmp, res);
        xfree(res);
        res = conv_tmp;
    }

    return res;
}

/**
 * @brief Evaluates a block, optionally placing its yield value into GF@$retval.
 */
static char *gen_block_value(CodegenContext *ctx, ASTNode *block, bool for_return, bool is_unit_ret) {
    if (block == NULL || block->data.block.count == 0) {
        if (for_return) {
            emit(ctx, "MOVE GF@$retval nil@nil\n");
            return NULL;
        }
        return cg_strdup("nil@nil");
    }

    int count = block->data.block.count;
    for (int i = 0; i < count - 1; i++) {
        gen_stmt(ctx, block->data.block.items[i]);
    }

    ASTNode *last = block->data.block.items[count - 1];
    switch (last->kind) {
        case AST_RETURN:
            gen_stmt(ctx, last);
            return for_return ? NULL : cg_strdup("nil@nil");

        case AST_VAR_DECL:
        case AST_ASSIGN:
        case AST_IF:
        case AST_WHILE:
            gen_stmt(ctx, last);
            if (for_return) {
                emit(ctx, "MOVE GF@$retval nil@nil\n");
                return NULL;
            }
            return cg_strdup("nil@nil");

        case AST_BLOCK:
            return gen_block_value(ctx, last, for_return, is_unit_ret);

        default: {
            char *val = gen_expr(ctx, last);
            if (for_return) {
                if (is_unit_ret) {
                    emit(ctx, "MOVE GF@$retval nil@nil\n");
                } else {
                    emit(ctx, "MOVE GF@$retval %s\n", val);
                }
                xfree(val);
                return NULL;
            }
            return val;
        }
    }
}

/**
 * @brief Generates IFJcode26 for a statement AST node.
 */
static void gen_stmt(CodegenContext *ctx, ASTNode *stmt) {
    if (stmt == NULL) {
        return;
    }

    switch (stmt->kind) {
        case AST_BLOCK:
            for (int i = 0; i < stmt->data.block.count; i++) {
                gen_stmt(ctx, stmt->data.block.items[i]);
            }
            break;

        case AST_VAR_DECL: {
            const char *cg_name = resolve_decl_codegen_name(ctx, stmt);
            char *init_val = gen_expr(ctx, stmt->data.var_decl.init_expr);
            emit(ctx, "MOVE LF@%s %s\n", cg_name, init_val);
            add_fallback_var(ctx, stmt, stmt->data.var_decl.name, cg_name);
            xfree(init_val);
            break;
        }

        case AST_ASSIGN: {
            const char *cg_name = resolve_var_codegen_name(ctx, stmt->symbol, stmt->data.assign.target_name);
            char *val = gen_expr(ctx, stmt->data.assign.value_expr);
            emit(ctx, "MOVE LF@%s %s\n", cg_name, val);
            xfree(val);
            break;
        }

        case AST_IF: {
            char *cond = gen_expr(ctx, stmt->data.if_stmt.condition);
            if (stmt->data.if_stmt.else_branch != NULL) {
                char *lbl_else = alloc_label(ctx, "if_else");
                char *lbl_end = alloc_label(ctx, "if_end");

                emit(ctx, "JUMPIFEQ %s %s bool@false\n", lbl_else, cond);
                xfree(cond);

                gen_stmt(ctx, stmt->data.if_stmt.then_branch);
                emit(ctx, "JUMP %s\n", lbl_end);
                emit(ctx, "LABEL %s\n", lbl_else);
                gen_stmt(ctx, stmt->data.if_stmt.else_branch);
                emit(ctx, "LABEL %s\n", lbl_end);

                xfree(lbl_else);
                xfree(lbl_end);
            } else {
                char *lbl_end = alloc_label(ctx, "if_end");

                emit(ctx, "JUMPIFEQ %s %s bool@false\n", lbl_end, cond);
                xfree(cond);

                gen_stmt(ctx, stmt->data.if_stmt.then_branch);
                emit(ctx, "LABEL %s\n", lbl_end);

                xfree(lbl_end);
            }
            break;
        }

        case AST_WHILE: {
            char *lbl_start = alloc_label(ctx, "while_start");
            char *lbl_end = alloc_label(ctx, "while_end");

            emit(ctx, "LABEL %s\n", lbl_start);
            char *cond = gen_expr(ctx, stmt->data.while_stmt.condition);
            emit(ctx, "JUMPIFEQ %s %s bool@false\n", lbl_end, cond);
            xfree(cond);

            gen_stmt(ctx, stmt->data.while_stmt.body);
            emit(ctx, "JUMP %s\n", lbl_start);
            emit(ctx, "LABEL %s\n", lbl_end);

            xfree(lbl_start);
            xfree(lbl_end);
            break;
        }

        case AST_RETURN: {
            if (stmt->data.ret_stmt.expr == NULL) {
                emit(ctx, "MOVE GF@$retval nil@nil\n");
            } else {
                char *ret_val = gen_expr(ctx, stmt->data.ret_stmt.expr);
                if (ctx->current_return_is_unit) {
                    emit(ctx, "MOVE GF@$retval nil@nil\n");
                } else {
                    emit(ctx, "MOVE GF@$retval %s\n", ret_val);
                }
                xfree(ret_val);
            }
            emit(ctx, "JUMP %s$epilogue\n", ctx->current_func_label);
            break;
        }

        default: {
            // Standalone expression statement: evaluate for side effects and discard
            char *discard = gen_expr(ctx, stmt);
            xfree(discard);
            break;
        }
    }
}

/**
 * @brief Emits a complete IFJcode26 function or lambda subroutine into target_buf.
 *
 * Buffers the function body first so that all local variables and temporaries
 * can be hoisted as single DEFVAR instructions right after PUSHFRAME.
 */
static void gen_function_impl(CodegenContext *ctx, const char *label, const ParamList *param_lists,
                              int list_count, Symbol *receiver_symbol, ASTNode *body,
                              bool is_unit_ret, CodeBuffer *target_buf) {
    SavedFuncState saved = save_func_state(ctx);

    ctx->current_func_label = label;
    ctx->current_return_is_unit = is_unit_ret;

    // Seed fallback name map with receiver and parameter symbols
    if (receiver_symbol != NULL && receiver_symbol->codegen_name != NULL) {
        add_fallback_var(ctx, NULL, NULL, receiver_symbol->codegen_name);
    }
    for (int i = 0; i < list_count; i++) {
        for (int j = 0; j < param_lists[i].param_count; j++) {
            const Symbol *psym = (param_lists[i].param_symbols != NULL) ? param_lists[i].param_symbols[j] : NULL;
            const char *pname = (param_lists[i].param_names != NULL) ? param_lists[i].param_names[j] : NULL;
            if (psym != NULL && psym->codegen_name != NULL) {
                add_fallback_var(ctx, NULL, pname, psym->codegen_name);
            }
        }
    }

    // Pre-collect all local declarations inside this frame
    collect_local_vars(ctx, body);

    // Generate body instructions into body_buf
    if (body != NULL && body->kind == AST_BLOCK) {
        gen_block_value(ctx, body, true, is_unit_ret);
    } else if (body != NULL) {
        char *val = gen_expr(ctx, body);
        if (is_unit_ret) {
            emit(ctx, "MOVE GF@$retval nil@nil\n");
        } else {
            emit(ctx, "MOVE GF@$retval %s\n", val);
        }
        xfree(val);
    } else {
        emit(ctx, "MOVE GF@$retval nil@nil\n");
    }

    // Emit function prologue, parameter copies, hoisted DEFVARs, body, and epilogue
    buf_printf(target_buf, "\nLABEL %s\n", label);
    buf_printf(target_buf, "PUSHFRAME\n");

    int arg_idx = 0;
    if (receiver_symbol != NULL && receiver_symbol->codegen_name != NULL) {
        buf_printf(target_buf, "DEFVAR LF@%s\n", receiver_symbol->codegen_name);
        buf_printf(target_buf, "MOVE LF@%s LF@$arg%d\n", receiver_symbol->codegen_name, arg_idx++);
    }
    for (int i = 0; i < list_count; i++) {
        for (int j = 0; j < param_lists[i].param_count; j++) {
            const Symbol *psym = (param_lists[i].param_symbols != NULL) ? param_lists[i].param_symbols[j] : NULL;
            if (psym != NULL && psym->codegen_name != NULL) {
                buf_printf(target_buf, "DEFVAR LF@%s\n", psym->codegen_name);
                buf_printf(target_buf, "MOVE LF@%s LF@$arg%d\n", psym->codegen_name, arg_idx);
            }
            arg_idx++;
        }
    }

    for (int i = 0; i < ctx->local_var_count; i++) {
        buf_printf(target_buf, "DEFVAR LF@%s\n", ctx->local_vars[i]);
    }
    for (int i = 0; i < ctx->temp_counter; i++) {
        buf_printf(target_buf, "DEFVAR LF@$tmp%d\n", i);
    }

    if (ctx->body_buf.len > 0) {
        buf_printf(target_buf, "%s", ctx->body_buf.data);
    }

    buf_printf(target_buf, "LABEL %s$epilogue\n", label);
    buf_printf(target_buf, "POPFRAME\n");
    buf_printf(target_buf, "RETURN\n");

    restore_func_state(ctx, saved);
}

/**
 * @brief Generates IFJcode26 for a top-level function or extension method AST_FUNC_DEF node.
 */
static void gen_func_def(CodegenContext *ctx, const ASTNode *func_node) {
    if (func_node == NULL || func_node->symbol == NULL || func_node->symbol->function_info == NULL) {
        return;
    }

    const FunctionInfo *info = func_node->symbol->function_info;
    const char *label = info->codegen_label;
    bool is_unit_ret = (info->return_type != NULL && info->return_type->kind == TYPE_UNIT);

    gen_function_impl(ctx, label, info->param_lists, info->list_count,
                      info->receiver_symbol, func_node->data.func_def.body,
                      is_unit_ret, &ctx->out_buf);
}

void codegen_generate(ASTNode *ast_root, FILE *out) {
    if (out == NULL) {
        out = stdout;
    }

    CodegenContext ctx;
    memset(&ctx, 0, sizeof(CodegenContext));
    buf_init(&ctx.out_buf);
    buf_init(&ctx.lambdas_buf);
    buf_init(&ctx.body_buf);

    // Emit IFJcode26 header and program bootstrap calling @main
    buf_printf(&ctx.out_buf,
        ".IFJcode26\n"
        "DEFVAR GF@$retval\n"
        "MOVE GF@$retval nil@nil\n"
        "CREATEFRAME\n"
        "CALL $main\n"
        "CLEARS\n"
        "EXIT int@0\n");

    // Emit built-in helper functions
    emit_builtins(&ctx.out_buf);

    // Emit all user functions and extension methods
    if (ast_root != NULL && ast_root->kind == AST_PROGRAM) {
        for (int i = 0; i < ast_root->data.block.count; i++) {
            const ASTNode *item = ast_root->data.block.items[i];
            if (item->kind == AST_FUNC_DEF) {
                gen_func_def(&ctx, item);
            } else if (item->kind == AST_EXT_BLOCK) {
                for (int j = 0; j < item->data.block.count; j++) {
                    gen_func_def(&ctx, item->data.block.items[j]);
                }
            }
        }
    }

    // Write main program and accumulated lambda functions to output stream
    fputs(ctx.out_buf.data, out);
    if (ctx.lambdas_buf.len > 0) {
        fputs(ctx.lambdas_buf.data, out);
    }

    free_func_var_tables(&ctx);
    buf_free(&ctx.body_buf);
    buf_free(&ctx.out_buf);
    buf_free(&ctx.lambdas_buf);
}

void codegen(ASTNode *ast_root) {
    codegen_generate(ast_root, stdout);
}
