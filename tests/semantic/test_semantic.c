/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file test_semantic.c
 * @brief Comprehensive unit and integration tests for the semantic analyzer
 *
 * @author Jakub Glezl (xglezlj00)
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdbool.h>
#include <unistd.h>
#include <sys/wait.h>

#include "../../src/scanner.h"
#include "../../src/parser.h"
#include "../../src/semantic.h"
#include "../../src/ast.h"

static int g_tests_run = 0;
static int g_tests_passed = 0;
static int g_tests_failed = 0;

/**
 * @brief Runs the complete compiler pipeline (scanner -> parser -> semantic analyzer)
 * on an open FILE stream inside a child process.
 */
static void run_pipeline_on_stream(FILE *f) {
    Scanner sc;
    scanner_init(&sc, f);

    // 1. Run Parser (which internally calls Scanner) to construct the AST
    ASTNode *ast = parse(&sc);

    // 2. Run Semantic Analyzer on the generated AST
    ScopeStack scope_stack;
    semantic_analyze(ast, &scope_stack);

    // 3. Free resources
    scope_stack_free(&scope_stack);
    ast_free(ast);
    scanner_buffer_destroy(&sc);
    fclose(f);

    exit(0);
}

/**
 * @brief Tries opening a test file across common project directory layouts.
 */
static FILE *open_test_file_any_path(const char *filename) {
    const char *base = strrchr(filename, '/');
    base = base ? (base + 1) : filename;

    char path_buf[512];
    const char *prefixes[] = {
        "tests/semantic/txt_tests/",
        "tests/semantic/",
        "txt_tests/",
        "./"
    };

    FILE *f = fopen(filename, "r");
    if (f) return f;

    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++) {
        snprintf(path_buf, sizeof(path_buf), "%s%s", prefixes[i], base);
        f = fopen(path_buf, "r");
        if (f) return f;
    }
    return NULL;
}

/**
 * @brief Runs the pipeline on an external .txt file and checks the expected exit code.
 */
static void check_semantic_file(const char *filepath, int expected_error, int line) {
    g_tests_run++;
    fflush(stdout);
    fflush(stderr);

    pid_t pid = fork();
    assert(pid >= 0);

    if (pid == 0) {
        if (expected_error != 0) {
            FILE *devnull = fopen("/dev/null", "w");
            if (devnull) {
                dup2(fileno(devnull), STDERR_FILENO);
                fclose(devnull);
            }
        }

        FILE *f = open_test_file_any_path(filepath);
        if (!f) {
            fprintf(stderr, "Error: Could not open test file '%s' in any known directory\n", filepath);
            exit(99);
        }

        run_pipeline_on_stream(f);
    }

    int status;
    waitpid(pid, &status, 0);

    if (!WIFEXITED(status)) {
        g_tests_failed++;
        fprintf(stderr, "  [FAIL] (line %d) File '%s' crashed with signal %d! (Expected exit %d)\n",
                line, filepath, WTERMSIG(status), expected_error);
        return;
    }

    int actual_error = WEXITSTATUS(status);
    if (actual_error != expected_error) {
        g_tests_failed++;
        fprintf(stderr, "  [FAIL] (line %d) File '%s': expected exit code %d, but got %d\n",
                line, filepath, expected_error, actual_error);
    } else {
        g_tests_passed++;
        printf("  [PASS] File '%s' (exit code %d)\n", filepath, expected_error);
    }
}

/**
 * @brief Runs the pipeline on an in-memory source string and checks the expected exit code.
 */
static void check_semantic_inline(const char *desc, const char *input, int expected_error, int line) {
    g_tests_run++;
    fflush(stdout);
    fflush(stderr);

    pid_t pid = fork();
    assert(pid >= 0);

    if (pid == 0) {
        if (expected_error != 0) {
            FILE *devnull = fopen("/dev/null", "w");
            if (devnull) {
                dup2(fileno(devnull), STDERR_FILENO);
                fclose(devnull);
            }
        }

        FILE *f = fmemopen((void *)input, strlen(input), "r");
        assert(f != NULL);
        run_pipeline_on_stream(f);
    }

    int status;
    waitpid(pid, &status, 0);

    if (!WIFEXITED(status)) {
        g_tests_failed++;
        fprintf(stderr, "  [FAIL] (line %d) %s\n"
                        "         Process crashed with signal %d (expected exit %d)\n"
                        "         Input:\n%s\n",
                line, desc, WTERMSIG(status), expected_error, input);
        return;
    }

    int actual_error = WEXITSTATUS(status);
    if (actual_error != expected_error) {
        g_tests_failed++;
        fprintf(stderr, "  [FAIL] (line %d) %s\n"
                        "         Expected exit code: %d, but got: %d\n"
                        "         Input:\n%s\n",
                line, desc, expected_error, actual_error, input);
    } else {
        g_tests_passed++;
    }
}

#define ASSERT_SEM_FILE(path, exp) \
    check_semantic_file((path), (exp), __LINE__)

#define ASSERT_SEM(desc, input, exp) \
    check_semantic_inline((desc), (input), (exp), __LINE__)

/* ========================================================================= *
 * 0. SCANNER (ERROR 1) & PARSER (ERROR 2) PIPELINE INTEGRATION              *
 * ========================================================================= */
static void test_scanner_and_parser_errors(void) {
    printf("--- Suite 0: Scanner (1) & Parser (2) sanity checks ---\n");

    ASSERT_SEM("Lexical error: leading zero in Int literal",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = 05\n", 1);

    ASSERT_SEM("Lexical error: invalid escape sequence in string",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = \"bad \\x escape\"\n", 1);

    ASSERT_SEM("Lexical error: tab used for indentation",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "\tval x = 1\n", 1);

    ASSERT_SEM("Syntax error: missing prologue",
               "@main def run(): Unit = ()\n", 2);

    ASSERT_SEM("Syntax error: top-level variable definition",
               "import ifj26.*\n"
               "val globalVar = 1\n"
               "@main def run(): Unit = ()\n", 2);

    ASSERT_SEM("Syntax error: chained relational operators",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = 1 < 2 < 3\n", 2);
}

/* ========================================================================= *
 * 1. VALID SEMANTIC PROGRAMS (EXIT CODE 0)                                  *
 * ========================================================================= */
static void test_valid_semantics(void) {
    printf("--- Suite 1: Valid semantics (Exit code 0) ---\n");

    // 1. Run the comprehensive external .txt test file
    ASSERT_SEM_FILE("valid_test.txt", 0);

    // 2. Implicit Int -> Double conversion across all contexts
    ASSERT_SEM("Valid: Implicit Int -> Double conversion in init, assign, args, return, expr",
               "import ifj26.*\n"
               "def acceptDouble(d: Double): Double = d + 1\n"
               "def returnDouble(): Double = 42\n"
               "@main def run(): Unit =\n"
               "    val d1: Double = 10\n"
               "    var d2: Double = 0.0\n"
               "    d2 = 7\n"
               "    val sum: Double = acceptDouble(5) + returnDouble()\n"
               "    val cmp: Boolean = (10 == 10.0) && (3 < 3.5) && (4.0 >= 4)\n", 0);

    // 3. Shadowing variables across nested scopes and shadowing function name
    ASSERT_SEM("Valid: Variable shadowing in if/else/while and shadowing function name",
               "import ifj26.*\n"
               "def helper(): Int = 10\n"
               "@main def run(): Unit =\n"
               "    val x: Int = 1\n"
               "    if x == 1 then\n"
               "        val x: String = \"shadow\"\n"
               "        val helper: Double = 2.5\n"
               "        print(x); print(helper)\n"
               "    else\n"
               "        val x: Boolean = false\n"
               "        print(x)\n"
               "    var i = 0\n"
               "    while i < 1 do\n"
               "        val x: Double = 9.9\n"
               "        i = i + 1\n", 0);

    // 4. Function ending with nested if-else where all branches return
    ASSERT_SEM("Valid: Recursive return verification in nested if-else (Spec 2.3 Rule 3)",
               "import ifj26.*\n"
               "def nestedReturn(a: Int, b: Int): Int =\n"
               "    if a > 0 then\n"
               "        if b > 0 then\n"
               "            return a + b\n"
               "        else\n"
               "            return a - b\n"
               "    else\n"
               "        return 0\n"
               "@main def run(): Unit =\n"
               "    val r = nestedReturn(1, 2)\n", 0);

    // 5. Function with omitted return type ending with if-else whose branches yield Unit
    ASSERT_SEM("Valid: Omitted return type ending with Unit if-else (Spec 2.3 Rule 3)",
               "import ifj26.*\n"
               "def logCond(x: Int) =\n"
               "    if x > 0 then\n"
               "        print(\"pos\")\n"
               "    else\n"
               "        print(\"neg\")\n"
               "@main def run(): Unit =\n"
               "    logCond(5)\n", 0);

    // 6. Same extension method name on different receiver types (Spec 5.9)
    ASSERT_SEM("Valid: Extension methods with identical name on different receiver types",
               "import ifj26.*\n"
               "extension (x: Int)\n"
               "    def info(): String = toStr(x)\n"
               "extension (s: String)\n"
               "    def info(): String = s\n"
               "@main def run(): Unit =\n"
               "    val a = 10.info()\n"
               "    val b = \"ok\".info()\n", 0);
}

/* ========================================================================= *
 * 2. SEMANTIC ERROR 3: UNDEFINED IDENTIFIER / MISSING @main                 *
 * ========================================================================= */
static void test_error_undefined(void) {
    printf("--- Suite 2: Error 3 (Undefined identifier / Missing @main) ---\n");

    ASSERT_SEM("Error 3: Missing @main (only helper function present)",
               "import ifj26.*\n"
               "def helper(): Unit = ()\n", 3);

    ASSERT_SEM("Error 3: Missing @main (empty program after prologue)",
               "import ifj26.*\n", 3);

    ASSERT_SEM("Error 3: Undefined variable in expression",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = unknownVar + 1\n", 3);

    ASSERT_SEM("Error 3: Variable used before its definition in the same block",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = laterVar + 1\n"
               "    val laterVar = 10\n", 3);

    ASSERT_SEM("Error 3: Variable used in its own initialization",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x: Int = x + 1\n", 3);

    ASSERT_SEM("Error 3: Variable defined inside 'if' branch used outside",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    if true then\n"
               "        val inner = 10\n"
               "    else\n"
               "        ()\n"
               "    print(inner)\n", 3);

    ASSERT_SEM("Error 3: Variable defined inside 'else' branch used outside",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    if true then\n"
               "        ()\n"
               "    else\n"
               "        val innerElse = 20\n"
               "    print(innerElse)\n", 3);

    ASSERT_SEM("Error 3: Variable defined inside 'while' body used outside",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    var i = 0\n"
               "    while i < 1 do\n"
               "        val loopLocal = 42\n"
               "        i = i + 1\n"
               "    print(loopLocal)\n", 3);

    ASSERT_SEM("Error 3: Local variable of one function used in another function",
               "import ifj26.*\n"
               "def f(): Unit =\n"
               "    val secret = 123\n"
               "@main def run(): Unit =\n"
               "    print(secret)\n", 3);

    ASSERT_SEM("Error 3: Call to undefined function",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    undefinedFunction(1, 2)\n", 3);

    ASSERT_SEM("Error 3: Call to undefined extension method on Int",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = 5\n"
               "    val y = x.nonExistentExt()\n", 3);

    ASSERT_SEM("Error 3: Call to Int extension method on a String receiver",
               "import ifj26.*\n"
               "extension (x: Int)\n"
               "    def twice: Int = x * 2\n"
               "@main def run(): Unit =\n"
               "    val s = \"hello\"\n"
               "    val r = s.twice\n", 3);

    ASSERT_SEM("Error 3: Undefined variable in interpolated string $id",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = s\"Hello $missingName\"\n", 3);

    ASSERT_SEM("Error 3: Undefined variable in interpolated string ${expr}",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = s\"Value: ${missingVal * 2}\"\n", 3);

    ASSERT_SEM("Error 3: Closure attempt in lambda (accessing enclosing function's local variable)",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val outerVar = 10\n"
               "    val fn = (x: Int) => x + outerVar\n", 3);

    ASSERT_SEM("Error 3: Closure attempt in lambda (accessing enclosing function's parameter)",
               "import ifj26.*\n"
               "def makeFn(param: Int): (Int) => Int =\n"
               "    return (x: Int) => x + param\n"
               "@main def run(): Unit = ()\n", 3);
}

/* ========================================================================= *
 * 3. SEMANTIC ERROR 4: REDEFINITION OF VARIABLE / FUNCTION / @main          *
 * ========================================================================= */
static void test_error_redefinition(void) {
    printf("--- Suite 3: Error 4 (Redefinition) ---\n");

    ASSERT_SEM("Error 4: Multiple @main functions",
               "import ifj26.*\n"
               "@main def mainOne(): Unit = ()\n"
               "@main def mainTwo(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Redefinition of 'val' in the same block",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = 1\n"
               "    val x = 2\n", 4);

    ASSERT_SEM("Error 4: Redefinition of 'val' as 'var' in the same block",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = 1\n"
               "    var x = 2\n", 4);

    ASSERT_SEM("Error 4: Redefinition of 'var' in the same nested block",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    if true then\n"
               "        var a = 10\n"
               "        var a = 20\n"
               "    else\n"
               "        ()\n", 4);

    ASSERT_SEM("Error 4: Duplicate parameter names in single parameter list",
               "import ifj26.*\n"
               "def f(a: Int, a: String): Unit = ()\n"
               "@main def run(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Duplicate parameter names across multiple parameter lists (PARAMLISTS)",
               "import ifj26.*\n"
               "def f(a: Int, b: Int)(b: Double): Unit = ()\n"
               "@main def run(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Duplicate parameter names in lambda expression",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn = (x: Int, x: Double) => 0\n", 4);

    ASSERT_SEM("Error 4: Redefinition of user function with identical signature",
               "import ifj26.*\n"
               "def foo(): Int = 1\n"
               "def foo(): Int = 2\n"
               "@main def run(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Function overloading (same name, different parameters - forbidden in IFJ26)",
               "import ifj26.*\n"
               "def foo(x: Int): Int = x\n"
               "def foo(x: Int, y: Int): Int = x + y\n"
               "@main def run(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Redefinition of parameterless function and regular function",
               "import ifj26.*\n"
               "def bar: Int = 1\n"
               "def bar(): Int = 2\n"
               "@main def run(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Redefinition of built-in function 'print'",
               "import ifj26.*\n"
               "def print(x: Int): Unit = ()\n"
               "@main def run(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Redefinition of built-in function 'strLength'",
               "import ifj26.*\n"
               "def strLength(s: String): Int = 0\n"
               "@main def run(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Duplicate extension method in the same extension block",
               "import ifj26.*\n"
               "extension (x: Int)\n"
               "    def dup(): Int = x\n"
               "    def dup(): Int = x * 2\n"
               "@main def run(): Unit = ()\n", 4);

    ASSERT_SEM("Error 4: Duplicate extension method for the same type across two extension blocks",
               "import ifj26.*\n"
               "extension (x: Int)\n"
               "    def step(): Int = x + 1\n"
               "extension (y: Int)\n"
               "    def step(a: Int): Int = y + a\n"
               "@main def run(): Unit = ()\n", 4);
}

/* ========================================================================= *
 * 4. SEMANTIC ERROR 5: WRONG ARGUMENTS / INVALID @main PARAMETERS           *
 * ========================================================================= */
static void test_error_arguments(void) {
    printf("--- Suite 4: Error 5 (Wrong argument count/types & @main params) ---\n");

    ASSERT_SEM("Error 5: @main function with a parameter",
               "import ifj26.*\n"
               "@main def run(x: Int): Unit = ()\n", 5);

    ASSERT_SEM("Error 5: @main function with multiple parameter lists",
               "import ifj26.*\n"
               "@main def run()(x: Int): Unit = ()\n", 5);

    ASSERT_SEM("Error 5: Too few arguments in user function call",
               "import ifj26.*\n"
               "def add(a: Int, b: Int): Int = a + b\n"
               "@main def run(): Unit =\n"
               "    val x = add(1)\n", 5);

    ASSERT_SEM("Error 5: Too many arguments in user function call",
               "import ifj26.*\n"
               "def add(a: Int, b: Int): Int = a + b\n"
               "@main def run(): Unit =\n"
               "    val x = add(1, 2, 3)\n", 5);

    ASSERT_SEM("Error 5: Passing arguments to 0-parameter function",
               "import ifj26.*\n"
               "def noop(): Unit = ()\n"
               "@main def run(): Unit =\n"
               "    noop(1)\n", 5);

    ASSERT_SEM("Error 5: Passing Double where Int is expected (no Double -> Int conversion)",
               "import ifj26.*\n"
               "def takeInt(x: Int): Int = x\n"
               "@main def run(): Unit =\n"
               "    val r = takeInt(3.14)\n", 5);

    ASSERT_SEM("Error 5: Passing String where Int is expected",
               "import ifj26.*\n"
               "def takeInt(x: Int): Int = x\n"
               "@main def run(): Unit =\n"
               "    val r = takeInt(\"42\")\n", 5);

    ASSERT_SEM("Error 5: Passing Boolean where Double is expected",
               "import ifj26.*\n"
               "def takeDouble(x: Double): Double = x\n"
               "@main def run(): Unit =\n"
               "    val r = takeDouble(true)\n", 5);

    // Built-in functions argument checks
    ASSERT_SEM("Error 5: Built-in 'print' with 0 arguments",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    print()\n", 5);

    ASSERT_SEM("Error 5: Built-in 'print' with 2 arguments",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    print(1, 2)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'readInt' with argument",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = readInt(1)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'readDouble' with argument",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = readDouble(1.0)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'readLine' with argument",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = readLine(\"prompt\")\n", 5);

    ASSERT_SEM("Error 5: Built-in 'readBoolean' with argument",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = readBoolean(true)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'toStr' with 2 arguments",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = toStr(1, 2)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'toInt' with String argument",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = toInt(\"123\")\n", 5);

    ASSERT_SEM("Error 5: Built-in 'toInt' with Boolean argument",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = toInt(true)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'strLength' with Int argument",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = strLength(123)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'subStr' with wrong argument count",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = subStr(\"abc\", 0)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'subStr' with Double index",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = subStr(\"abc\", 0.5, 2)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'ord' with wrong argument types",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val c = ord(123, 0)\n", 5);

    ASSERT_SEM("Error 5: Built-in 'chr' with Double argument",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = chr(65.0)\n", 5);

    // PARAMLISTS argument errors
    ASSERT_SEM("Error 5: Calling parameterless function with parentheses (Spec 5.10)",
               "import ifj26.*\n"
               "def constVal: Int = 42\n"
               "@main def run(): Unit =\n"
               "    val x = constVal()\n", 5);

    ASSERT_SEM("Error 5: Calling function with () without parentheses (Spec 5.10)",
               "import ifj26.*\n"
               "def getVal(): Int = 42\n"
               "@main def run(): Unit =\n"
               "    val x: Int = getVal()()\n", 5);

    ASSERT_SEM("Error 5: Partial application (fewer argument lists) in curried call",
               "import ifj26.*\n"
               "def curried(a: Int)(b: Int): Int = a + b\n"
               "@main def run(): Unit =\n"
               "    val x = curried(1)\n", 5);

    ASSERT_SEM("Error 5: Too many argument lists in curried call",
               "import ifj26.*\n"
               "def curried(a: Int)(b: Int): Int = a + b\n"
               "@main def run(): Unit =\n"
               "    val x = curried(1)(2)(3)\n", 5);

    ASSERT_SEM("Error 5: Omitting empty parameter list in curried call",
               "import ifj26.*\n"
               "def step()(v: Int): Int = v + 1\n"
               "@main def run(): Unit =\n"
               "    val x = step(10)\n", 5);

    ASSERT_SEM("Error 5: Wrong argument type in second parameter list of curried call",
               "import ifj26.*\n"
               "def curried(a: Int)(b: Int): Int = a + b\n"
               "@main def run(): Unit =\n"
               "    val x = curried(1)(\"bad\")\n", 5);

    // EXTKW argument errors
    ASSERT_SEM("Error 5: Calling parameterless extension method with () (Spec 5.9)",
               "import ifj26.*\n"
               "extension (x: Int)\n"
               "    def twice: Int = x * 2\n"
               "@main def run(): Unit =\n"
               "    val r = 5.twice()\n", 5);

    ASSERT_SEM("Error 5: Calling () extension method without parentheses (Spec 5.9)",
               "import ifj26.*\n"
               "extension (x: Int)\n"
               "    def foo(): Int = x * 2\n"
               "@main def run(): Unit =\n"
               "    val r = 5.foo\n", 5);

    ASSERT_SEM("Error 5: Wrong argument type in extension method call",
               "import ifj26.*\n"
               "extension (x: Int)\n"
               "    def add(y: Int): Int = x + y\n"
               "@main def run(): Unit =\n"
               "    val r = 5.add(\"bad\")\n", 5);

    // LAMBDAS argument errors
    ASSERT_SEM("Error 5: Calling lambda with wrong argument type",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn = (x: Int) => x + 1\n"
               "    val r = fn(3.14)\n", 5);

    ASSERT_SEM("Error 5: Calling lambda with wrong argument count",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn = (x: Int, y: Int) => x + y\n"
               "    val r = fn(1)\n", 5);

    ASSERT_SEM("Error 5: Passing incompatible lambda to higher-order function",
               "import ifj26.*\n"
               "def apply(x: Int, fn: (Int) => Int): Int = fn(x)\n"
               "@main def run(): Unit =\n"
               "    val r = apply(5, (s: String) => 1)\n", 5);
}

/* ========================================================================= *
 * 5. SEMANTIC ERROR 6: TYPE MISMATCH & TYPE INFERENCE ERRORS                *
 * ========================================================================= */
static void test_error_type_mismatch(void) {
    printf("--- Suite 5: Error 6 (Type incompatibility & Inference errors) ---\n");

    // @main return type checks
    ASSERT_SEM("Error 6: @main returning Int instead of Unit",
               "import ifj26.*\n"
               "@main def run(): Int = 0\n", 6);

    ASSERT_SEM("Error 6: @main without explicit Unit return type returning Int",
               "import ifj26.*\n"
               "@main def run() = 42\n", 6);

    // Variable initialization & assignment type mismatches
    ASSERT_SEM("Error 6: Initializing Int variable with Double literal",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x: Int = 3.14\n", 6);

    ASSERT_SEM("Error 6: Initializing Int variable with String literal",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x: Int = \"hello\"\n", 6);

    ASSERT_SEM("Error 6: Initializing String variable with Boolean literal",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s: String = true\n", 6);

    ASSERT_SEM("Error 6: Initializing Boolean variable with Int literal",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b: Boolean = 1\n", 6);

    ASSERT_SEM("Error 6: Assigning Double to mutable Int variable",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    var x: Int = 10\n"
               "    x = 2.5\n", 6);

    ASSERT_SEM("Error 6: Assigning String to mutable Double variable",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    var d: Double = 1.0\n"
               "    d = \"wrong\"\n", 6);

    // Arithmetic & String operator type mismatches
    ASSERT_SEM("Error 6: String + Int (automatic conversion to String is forbidden)",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = \"num: \" + 5\n", 6);

    ASSERT_SEM("Error 6: Int + String",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = 5 + \"num\"\n", 6);

    ASSERT_SEM("Error 6: Subtracting Strings",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = \"abc\" - \"c\"\n", 6);

    ASSERT_SEM("Error 6: Multiplying String by Int",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val s = \"a\" * 3\n", 6);

    ASSERT_SEM("Error 6: Adding Booleans",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = true + false\n", 6);

    ASSERT_SEM("Error 6: Adding Unit values",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val u = () + ()\n", 6);

    ASSERT_SEM("Error 6: Unary minus on String",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = -\"hello\"\n", 6);

    ASSERT_SEM("Error 6: Unary minus on Boolean",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = -true\n", 6);

    // Relational & Equality operator type mismatches
    ASSERT_SEM("Error 6: Relational '<' between Int and String",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = 10 < \"20\"\n", 6);

    ASSERT_SEM("Error 6: Relational '<' between Booleans (Spec 3: only numbers or strings)",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = false < true\n", 6);

    ASSERT_SEM("Error 6: Relational '>=' between Unit values",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = () >= ()\n", 6);

    ASSERT_SEM("Error 6: Equality '==' between Int and String",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = 10 == \"10\"\n", 6);

    ASSERT_SEM("Error 6: Inequality '!=' between Boolean and Int",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = true != 1\n", 6);

    // Logical operators & Control flow conditions
    ASSERT_SEM("Error 6: Logical NOT '!' on Int operand",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = !0\n", 6);

    ASSERT_SEM("Error 6: Logical AND '&&' with Int operand",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = true && 1\n", 6);

    ASSERT_SEM("Error 6: Logical OR '||' with String operand",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val b = \"true\" || false\n", 6);

    ASSERT_SEM("Error 6: Non-Boolean condition in 'if' statement",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    if 42 then\n"
               "        ()\n"
               "    else\n"
               "        ()\n", 6);

    ASSERT_SEM("Error 6: Non-Boolean condition in 'else if' branch",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    if true then\n"
               "        ()\n"
               "    else if \"cond\" then\n"
               "        ()\n", 6);

    ASSERT_SEM("Error 6: Non-Boolean condition in 'while' loop",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    while 1 do\n"
               "        ()\n", 6);

    // Function return rules (Spec 2.3)
    ASSERT_SEM("Error 6: Implicit return value incompatible with declared return type",
               "import ifj26.*\n"
               "def getInt(): Int =\n"
               "    \"not an int\"\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Explicit 'return' value incompatible with declared return type",
               "import ifj26.*\n"
               "def getInt(): Int =\n"
               "    return 3.14\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Bare 'return' in a function returning Int (Spec 2.3 Rule 1)",
               "import ifj26.*\n"
               "def getInt(): Int =\n"
               "    return\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Bare 'return' in function without explicit return type (Spec 2.3 Rule 1)",
               "import ifj26.*\n"
               "def f() =\n"
               "    return\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Function containing 'return expr' without explicit return type (Spec 2.3)",
               "import ifj26.*\n"
               "def f(x: Int) =\n"
               "    return x + 1\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Direct recursive function missing explicit return type (Spec 2.3)",
               "import ifj26.*\n"
               "def rec(n: Int) =\n"
               "    rec(n - 1)\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Mutually recursive functions missing explicit return type (Spec 2.3)",
               "import ifj26.*\n"
               "def ping(n: Int) = pong(n - 1)\n"
               "def pong(n: Int): Int = ping(n - 1)\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Non-Unit function ending with variable definition (yields Unit - Spec 2.3 Rule 2)",
               "import ifj26.*\n"
               "def badEnd(): Int =\n"
               "    val x = 10\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Non-Unit function ending with assignment (yields Unit - Spec 2.3 Rule 2)",
               "import ifj26.*\n"
               "def badEnd(): Int =\n"
               "    var x = 10\n"
               "    x = 20\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Non-Unit function ending with while loop (yields Unit - Spec 2.3 Rule 2)",
               "import ifj26.*\n"
               "def badEnd(): Int =\n"
               "    var i = 0\n"
               "    while i < 5 do\n"
               "        return 1\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Non-Unit function ending with if-else without 'return' in branches (Spec 2.3 Rule 3)",
               "import ifj26.*\n"
               "def badIf(x: Int): Int =\n"
               "    if x > 0 then\n"
               "        1\n"
               "    else\n"
               "        2\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Non-Unit function ending with if-else where only one branch has 'return'",
               "import ifj26.*\n"
               "def halfReturn(x: Int): Int =\n"
               "    if x > 0 then\n"
               "        return 1\n"
               "    else\n"
               "        2\n"
               "@main def run(): Unit = ()\n", 6);

    ASSERT_SEM("Error 6: Non-Unit function ending with short 'if' without 'else' (missing else is Unit)",
               "import ifj26.*\n"
               "def shortIfReturn(x: Int): Int =\n"
               "    if x > 0 then\n"
               "        return 1\n"
               "@main def run(): Unit = ()\n", 6);

    // LAMBDAS type errors
    ASSERT_SEM("Error 6: Assigning regular function to variable without explicit type (Spec 5.7)",
               "import ifj26.*\n"
               "def foo(x: Int): Int = x + 1\n"
               "@main def run(): Unit =\n"
               "    val f = foo\n", 6);

    ASSERT_SEM("Error 6: Assigning regular function to incompatible function type variable",
               "import ifj26.*\n"
               "def foo(x: Int): Int = x + 1\n"
               "@main def run(): Unit =\n"
               "    val f: (String) => Int = foo\n", 6);

    ASSERT_SEM("Error 6: Lambda return type incompatible with variable's explicit function type",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn: (Int) => Int = (x: Int) => \"string instead of int\"\n", 6);

    ASSERT_SEM("Error 6: Lambda parameter type incompatible with variable's explicit function type",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn: (Int) => Int = (x: String) => 42\n", 6);

    ASSERT_SEM("Error 6: Calling an Int variable as if it were a function",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val notAFunc: Int = 10\n"
               "    val r = notAFunc(5)\n", 6);
}

/* ========================================================================= *
 * 6. SEMANTIC ERROR 7: IMMUTABILITY VIOLATION (val / PARAMETERS)            *
 * ========================================================================= */
static void test_error_immutability(void) {
    printf("--- Suite 6: Error 7 (Assignment to immutable val or parameter) ---\n");

    ASSERT_SEM("Error 7: Reassigning an immutable 'val' variable",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x: Int = 10\n"
               "    x = 20\n", 7);

    ASSERT_SEM("Error 7: Reassigning an inferred 'val' variable inside nested block",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val x = \"immutable\"\n"
               "    if true then\n"
               "        x = \"mutated\"\n"
               "    else\n"
               "        ()\n", 7);

    ASSERT_SEM("Error 7: Reassigning a formal function parameter",
               "import ifj26.*\n"
               "def mutateParam(p: Int): Unit =\n"
               "    p = p + 1\n"
               "@main def run(): Unit =\n"
               "    mutateParam(5)\n", 7);

    ASSERT_SEM("Error 7: Reassigning a parameter from a second curried parameter list (PARAMLISTS)",
               "import ifj26.*\n"
               "def curried(a: Int)(b: Int): Unit =\n"
               "    b = 99\n"
               "@main def run(): Unit = ()\n", 7);

    ASSERT_SEM("Error 7: Reassigning the receiver parameter of an extension method (EXTKW)",
               "import ifj26.*\n"
               "extension (self: Int)\n"
               "    def mutate(): Unit =\n"
               "        self = 0\n"
               "@main def run(): Unit = ()\n", 7);

    ASSERT_SEM("Error 7: Reassigning a method parameter of an extension method (EXTKW)",
               "import ifj26.*\n"
               "extension (self: Int)\n"
               "    def mutateArg(arg: Int): Unit =\n"
               "        arg = 0\n"
               "@main def run(): Unit = ()\n", 7);

    ASSERT_SEM("Error 7: Reassigning a lambda parameter inside lambda body (LAMBDAS)",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn = (x: Int) =>\n"
               "        x = x + 1\n"
               "        x\n", 7);
}

/* ========================================================================= *
 * 7. SEMANTIC ERROR 10: OTHER SEMANTIC ERRORS                               *
 * ========================================================================= */
static void test_error_other_semantic(void) {
    printf("--- Suite 7: Error 10 (Other semantic errors) ---\n");

    ASSERT_SEM("Error 10: 'return' with value inside a lambda block body (Spec 5.7 & Section 6)",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn: (Int) => Int = (x: Int) =>\n"
               "        return x + 1\n", 10);

    ASSERT_SEM("Error 10: Bare 'return' inside a Unit lambda block body (Spec 5.7)",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn: () => Unit = () =>\n"
               "        return\n", 10);

    ASSERT_SEM("Error 10: 'return' inside nested if-branch of a lambda block body (Spec 5.7)",
               "import ifj26.*\n"
               "@main def run(): Unit =\n"
               "    val fn: (Int) => Int = (x: Int) =>\n"
               "        if x > 0 then\n"
               "            return x\n"
               "        else\n"
               "            0\n", 10);
}

int main(void) {
    printf("============================================================\n");
    printf("   IFJ26 SEMANTIC ANALYZER COMPREHENSIVE TEST SUITE\n");
    printf("============================================================\n\n");

    test_scanner_and_parser_errors();
    test_valid_semantics();
    test_error_undefined();
    test_error_redefinition();
    test_error_arguments();
    test_error_type_mismatch();
    test_error_immutability();
    test_error_other_semantic();

    printf("\n============================================================\n");
    printf("   SUMMARY: %d total | %d passed | %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);
    printf("============================================================\n");

    return (g_tests_failed == 0) ? 0 : 1;
}