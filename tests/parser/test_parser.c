/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file test_parser.c
 * @brief Unit tests for the syntactic analyzer (parser)
 *
 * @author Martin Viktor (xviktom00)
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>
#include <sys/wait.h>

#include "../../src/scanner.h"
#include "../../src/parser.h"

/**
 * @brief Asserts that the given input string results in a specific exit code.
 * 
 * Runs the parser in a child process to catch fatal errors:
 * - Exit code 0: Successful syntax analysis until EOF
 * - Exit code 1: Lexical / indentation error caught during scanning
 * - Exit code 2: Syntax error caught during parsing
 * 
 * Stderr is suppressed for expected negative tests (expected != 0) to keep
 * test output clean, but kept enabled for positive tests to aid debugging.
 * 
 * @param input The source code string to be parsed
 * @param expected_exit_code The expected process exit code (0 for success, 1 for lexical error, 2 for syntax error)
 */
static void assert_parse(const char *input, int expected_exit_code) {
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        if (expected_exit_code != 0) {
            FILE *devnull = fopen("/dev/null", "w");
            if (devnull) {
                dup2(fileno(devnull), STDERR_FILENO);
                fclose(devnull);
            }
        }
        
        Scanner sc;
        FILE *f = fmemopen((void *)input, strlen(input), "r");
        assert(f != NULL);
        scanner_init(&sc, f);
        
        parse(&sc);
        
        scanner_buffer_destroy(&sc);
        fclose(f);
        exit(0);
    }

    int status;
    waitpid(pid, &status, 0);
    assert(WIFEXITED(status));
    if (WEXITSTATUS(status) != expected_exit_code) {
        fprintf(stderr, "assert_parse failed!\nInput:\n%s\nExpected exit code: %d, actual exit code: %d\n",
                input, expected_exit_code, WEXITSTATUS(status));
    }
    assert(WEXITSTATUS(status) == expected_exit_code);
}

/**
 * @brief Tests the required 'import ifj26.*' prologue
 */
static void test_prologue(void) {
    // Valid minimal prologue with EOF
    assert_parse("import ifj26.*\n", 0);
    
    // Valid prologue with leading blank lines
    assert_parse("\n\nimport ifj26.*\n", 0);
    
    // Valid prologue with trailing blank lines
    assert_parse("import ifj26.*\n\n\n", 0);
    
    // Valid prologue preceded by line comment
    assert_parse("// comment before import\nimport ifj26.*\n", 0);
    
    // Valid prologue preceded by block comment
    assert_parse("/* block comment */ import ifj26.*\n", 0);

    // Invalid prologue: empty input
    assert_parse("", 2);
    
    // Invalid prologue: only whitespace / newlines
    assert_parse("\n\n", 2);

    // Invalid prologue: missing completely (starts directly with def)
    assert_parse("def foo(): Unit = ()\n", 2);
    
    // Invalid prologue: typo in 'import' keyword
    assert_parse("imprt ifj26.*\n", 2);
    
    // Invalid prologue: typo in package name
    assert_parse("import ifj27.*\n", 2);
    assert_parse("import ifj.*\n", 2);
    assert_parse("import ifj26_beta.*\n", 2);
    assert_parse("import scala.*\n", 2);
    
    // Invalid prologue: missing dot before asterisk
    assert_parse("import ifj26*\n", 2);
    
    // Invalid prologue: missing asterisk
    assert_parse("import ifj26.\n", 2);
    
    // Invalid prologue: double dot
    assert_parse("import ifj26..*\n", 2);
    
    // Invalid prologue: extra trailing tokens on same line
    assert_parse("import ifj26.* extra\n", 2);
    
    // Invalid prologue: missing newline after prologue
    assert_parse("import ifj26.* def foo(): Unit = ()\n", 2);

    printf("  [PASS] test_prologue\n");
}

/**
 * @brief Tests top-level structure (@main, functions, extensions, stray tokens)
 */
static void test_top_level(void) {
    // Valid: single function
    assert_parse("import ifj26.*\n"
                 "def foo(): Unit = ()\n", 0);

    // Valid: multiple functions in sequence
    assert_parse("import ifj26.*\n"
                 "def foo(): Unit = ()\n"
                 "def bar(): Unit = ()\n"
                 "def baz(): Unit = ()\n", 0);

    // Valid: @main as first item
    assert_parse("import ifj26.*\n"
                 "@main def run(): Unit = ()\n"
                 "def helper(): Unit = ()\n", 0);

    // Valid: @main as last item
    assert_parse("import ifj26.*\n"
                 "def helper(): Unit = ()\n"
                 "@main def run(): Unit = ()\n", 0);

    // Valid: newline between @main and def
    assert_parse("import ifj26.*\n"
                 "@main\n"
                 "def run(): Unit = ()\n", 0);

    // Valid: extension and function mixed
    assert_parse("import ifj26.*\n"
                 "def f1(): Unit = ()\n"
                 "extension (x: Int)\n"
                 "    def double(): Int = x * 2\n"
                 "def f2(): Unit = ()\n", 0);

    // Invalid: top-level variable definition (val)
    assert_parse("import ifj26.*\n"
                 "val x = 1\n", 2);

    // Invalid: top-level variable definition (var)
    assert_parse("import ifj26.*\n"
                 "var x: Int = 1\n", 2);

    // Invalid: top-level expression
    assert_parse("import ifj26.*\n"
                 "1 + 2\n", 2);

    // Invalid: top-level function call
    assert_parse("import ifj26.*\n"
                 "println(\"hello\")\n", 2);

    // Invalid: top-level assignment
    assert_parse("import ifj26.*\n"
                 "x = 5\n", 2);

    // Invalid: top-level if statement
    assert_parse("import ifj26.*\n"
                 "if true then\n"
                 "    ()\n", 2);

    // Invalid: top-level while loop
    assert_parse("import ifj26.*\n"
                 "while true do\n"
                 "    ()\n", 2);

    // Invalid: top-level return
    assert_parse("import ifj26.*\n"
                 "return\n", 2);

    // Invalid: unknown annotation
    assert_parse("import ifj26.*\n"
                 "@test def foo(): Unit = ()\n", 2);

    // Invalid: bare '@' without identifier
    assert_parse("import ifj26.*\n"
                 "@ def foo(): Unit = ()\n", 2);

    // Invalid: @main followed by val instead of def
    assert_parse("import ifj26.*\n"
                 "@main val x = 1\n", 2);

    // Invalid: stray closing delimiter at top level
    assert_parse("import ifj26.*\n"
                 ")\n", 2);
    assert_parse("import ifj26.*\n"
                 "}\n", 2);

    // Invalid: stray operator at top level
    assert_parse("import ifj26.*\n"
                 "+\n", 2);

    printf("  [PASS] test_top_level\n");
}

/**
 * @brief Tests function declarations, parameters, currying, and return types
 */
static void test_function_declarations(void) {
    // Valid: parameterless function without parentheses (PARAMLISTS)
    assert_parse("import ifj26.*\n"
                 "def value: Int = 42\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f = ()\n", 0);

    // Valid: 0 parameters
    assert_parse("import ifj26.*\n"
                 "def f(): Unit = ()\n", 0);

    // Valid: 1 parameter
    assert_parse("import ifj26.*\n"
                 "def f(x: Int): Unit = ()\n", 0);

    // Valid: multiple parameters of all basic types
    assert_parse("import ifj26.*\n"
                 "def f(a: Int, b: Double, c: String, d: Boolean, e: Unit): Unit = ()\n", 0);

    // Valid: trailing comma in parameter list followed by newline (PARAMLISTS)
    assert_parse("import ifj26.*\n"
                 "def f(a: Int, b: Double,\n"
                 "     ): Unit = ()\n", 0);

    // Invalid: trailing comma without newline before ')'
    assert_parse("import ifj26.*\n"
                 "def f(a: Int, b: Double, ): Unit = ()\n", 2);

    // Valid: currying / multiple parameter lists (PARAMLISTS)
    assert_parse("import ifj26.*\n"
                 "def f(a: Int)(b: String): Unit = ()\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(a: Int)()(b: Double): Unit = ()\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f()(x: Int): Unit = ()\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f()(): Unit = ()\n", 0);

    // Valid: omitted return type
    assert_parse("import ifj26.*\n"
                 "def f() = ()\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(x: Int) = x + 1\n", 0);

    // Valid: basic return types
    assert_parse("import ifj26.*\n"
                 "def f1(): Int = 0\n"
                 "def f2(): Double = 0.0\n"
                 "def f3(): String = \"\"\n"
                 "def f4(): Boolean = true\n"
                 "def f5(): Unit = ()\n", 0);

    // Valid: higher-order function parameter types (LAMBDAS)
    assert_parse("import ifj26.*\n"
                 "def f(cb: () => Unit): Unit = ()\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(cb: (Int) => Int): Int = 0\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(cb: (Int, String) => Boolean): Boolean = true\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(cb: (Int, Double, String, Boolean, Unit) => Unit): Unit = ()\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(cb: (Int) => (Double) => String): Unit = ()\n", 0);

    // Valid: higher-order function return types
    assert_parse("import ifj26.*\n"
                 "def f(): () => Unit = ()\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): (Int, Int) => Int = ()\n", 0);

    // Invalid: missing function identifier
    assert_parse("import ifj26.*\n"
                 "def (): Unit = ()\n", 2);

    // Invalid: keywords as function names
    assert_parse("import ifj26.*\ndef if(): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef while(): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef def(): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef return(): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef val(): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef var(): Unit = ()\n", 2);

    // Invalid: number or string literal as function name
    assert_parse("import ifj26.*\ndef 123(): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef \"myFunc\"(): Unit = ()\n", 2);

    // Invalid: missing parameter opening paren
    assert_parse("import ifj26.*\ndef f): Unit = ()\n", 2);

    // Invalid: missing parameter closing paren
    assert_parse("import ifj26.*\ndef f(: Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x: Int: Unit = ()\n", 2);

    // Invalid: missing colon in parameter definition
    assert_parse("import ifj26.*\ndef f(x Int): Unit = ()\n", 2);

    // Invalid: missing type in parameter definition
    assert_parse("import ifj26.*\ndef f(x: ): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x, y: Int): Unit = ()\n", 2);

    // Invalid: missing parameter name
    assert_parse("import ifj26.*\ndef f(: Int): Unit = ()\n", 2);

    // Invalid: invalid / unknown parameter type
    assert_parse("import ifj26.*\ndef f(a: UnknownType): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(a: int): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(a: void): Unit = ()\n", 2);

    // Invalid: leading or consecutive commas in parameter list
    assert_parse("import ifj26.*\ndef f(, x: Int): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x: Int,, y: Int): Unit = ()\n", 2);

    // Invalid: missing '=' after function header
    assert_parse("import ifj26.*\ndef f(): Unit\n    ()\n", 2);
    assert_parse("import ifj26.*\ndef f()\n    ()\n", 2);

    // Invalid: incomplete function type in parameter
    assert_parse("import ifj26.*\ndef f(fn: (Int) =>): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(fn: (Int Int)): Unit = ()\n", 2);

    printf("  [PASS] test_function_declarations\n");
}

/**
 * @brief Tests single-line expression bodies and multi-line indented block bodies
 */
static void test_function_bodies(void) {
    // Valid: single-line literal expression body
    assert_parse("import ifj26.*\n"
                 "def f(): Int = 42\n", 0);

    // Valid: single-line binary arithmetic expression body
    assert_parse("import ifj26.*\n"
                 "def add(a: Int, b: Int): Int = a + b\n", 0);

    // Valid: single-line function call body
    assert_parse("import ifj26.*\n"
                 "def len(s: String): Int = s.length()\n", 0);

    // Valid: single-line unit literal body
    assert_parse("import ifj26.*\n"
                 "def noop(): Unit = ()\n", 0);

    // Valid: multi-line indented block body with variable definitions and return expression
    assert_parse("import ifj26.*\n"
                 "def compute(x: Int): Int =\n"
                 "    val y = x * 2\n"
                 "    val z = y + 10\n"
                 "    z\n", 0);

    // Valid: multi-line block body ending with an expression
    assert_parse("import ifj26.*\n"
                 "def greeting(): String =\n"
                 "    val prefix = \"Hello, \"\n"
                 "    prefix + \"world!\"\n", 0);

    // Valid: multi-line block body with return statement
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    val x = 1\n"
                 "    return x\n", 0);

    // Valid: block body with semicolon separators
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val a = 1; val b = 2; ()\n", 0);

    // Invalid: missing indentation when body is on next line
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "val x = 1\n", 2);

    // Invalid: completely missing body (EOF immediately after '=')
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =", 2);

    printf("  [PASS] test_function_bodies\n");
}

/**
 * @brief Tests immutable (val) and mutable (var) variable definitions
 */
static void test_variable_definitions(void) {
    // Valid: val with inferred types
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val i = 42\n"
                 "    val d = 3.14\n"
                 "    val s = \"text\"\n"
                 "    val ms = \"\"\"line 1\nline 2\"\"\"\n"
                 "    val t = true\n"
                 "    val b = false\n"
                 "    val u = ()\n", 0);

    // Valid: var with inferred types
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var count = 0\n"
                 "    var rate = 1.5\n", 0);

    // Valid: val with explicit type annotations
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val a: Int = 10\n"
                 "    val b: Double = 2.0\n"
                 "    val c: String = \"hello\"\n"
                 "    val d: Boolean = true\n"
                 "    val e: Unit = ()\n", 0);

    // Valid: var with explicit type annotations
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var x: Int = 0\n"
                 "    var msg: String = \"init\"\n", 0);

    // Valid: variable initialized with complex arithmetic expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val res = (1 + 2) * 3 / 4 - 5\n", 0);

    // Valid: variable initialized with function call
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val len = str.length()\n"
                 "    val sum = add(10, 20)\n", 0);

    // Valid: variable with function type annotation
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val fn: (Int) => Int = helper\n", 0);

    // Invalid: missing variable identifier
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val = 1\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    var = 2\n", 2);

    // Invalid: keyword as variable name
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val def = 1\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val if = 2\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val else = 3\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val while = 4\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    var return = 5\n", 2);

    // Invalid: literal as variable identifier
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val 123 = 1\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val \"name\" = 2\n", 2);

    // Invalid: missing '=' in variable definition
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x 1\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x: Int 5\n", 2);

    // Invalid: missing expression after '='
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x =\n", 2);

    // Invalid: colon without type
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x: = 1\n", 2);

    // Invalid: unknown type annotation
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x: Float = 1.0\n", 2);

    // Invalid: incomplete expression after '='
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = 1 +\n", 2);

    printf("  [PASS] test_variable_definitions\n");
}

/**
 * @brief Tests assignment statements
 */
static void test_assignments(void) {
    // Valid: simple assignment to variable
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var x = 0\n"
                 "    x = 10\n", 0);

    // Valid: assignment from another variable
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var x = 1\n"
                 "    var y = 2\n"
                 "    x = y\n", 0);

    // Valid: assignment from complex expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var x = 0\n"
                 "    x = (a + b) * c / 2 - 1\n", 0);

    // Valid: assignment from function call
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var s = \"\"\n"
                 "    s = foo(1, 2)\n", 0);

    // Valid: assignment from chained member call
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var v = 0\n"
                 "    v = obj.method().prop\n", 0);

    // Valid: assignment from boolean / relational expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var flag = false\n"
                 "    flag = x < y && a != b\n", 0);

    // Valid: assignment of unit literal
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    var u: Unit = ()\n"
                 "    u = ()\n", 0);

    // Invalid: missing RHS expression
    assert_parse("import ifj26.*\ndef f(): Unit =\n    x =\n", 2);

    // Invalid: assignment to literal
    assert_parse("import ifj26.*\ndef f(): Unit =\n    42 = x\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    \"hello\" = y\n", 2);

    // Invalid: assignment to parenthesized expression
    assert_parse("import ifj26.*\ndef f(): Unit =\n    (x + 1) = y\n", 2);

    // Invalid: double assignment operator
    assert_parse("import ifj26.*\ndef f(): Unit =\n    x = = 1\n", 2);

    printf("  [PASS] test_assignments\n");
}

/**
 * @brief Tests if-then, if-then-else, and else-if chains
 */
static void test_if_else(void) {
    // Valid: simple if-then with single statement
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if x > 0 then\n"
                 "        y = 1\n", 0);

    // Valid: if-then with multiple statements
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if flag then\n"
                 "        val temp = 10\n"
                 "        y = temp * 2\n", 0);

    // Valid: if-then-else
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if a == b then\n"
                 "        res = 1\n"
                 "    else\n"
                 "        res = 0\n", 0);

    // Valid: if-then-else-if
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if x < 0 then\n"
                 "        sign = -1\n"
                 "    else if x == 0 then\n"
                 "        sign = 0\n"
                 "    else\n"
                 "        sign = 1\n", 0);

    // Valid: multi-branch else-if chain without final else
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if c == 1 then\n"
                 "        r = 10\n"
                 "    else if c == 2 then\n"
                 "        r = 20\n"
                 "    else if c == 3 then\n"
                 "        r = 30\n", 0);

    // Valid: complex boolean conditions in if
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if !done && (x >= 0 && x <= 100) || override then\n"
                 "        process()\n", 0);

    // Valid: function call in if condition
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if is_valid(x) && has_more() then\n"
                 "        fetch()\n", 0);

    // Valid: nested if statements inside then and else
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if a then\n"
                 "        if b then\n"
                 "            x = 1\n"
                 "        else\n"
                 "            x = 2\n"
                 "    else\n"
                 "        if c then\n"
                 "            x = 3\n"
                 "        else\n"
                 "            x = 4\n", 0);

    // Invalid: missing condition
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if then\n        ()\n", 2);

    // Invalid: missing 'then' keyword
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if x > 0\n        ()\n", 2);

    // Invalid: missing newline after 'then'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if x > 0 then ()\n", 2);

    // Invalid: missing newline after 'else'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if x > 0 then\n        ()\n    else ()\n", 2);

    // Invalid: incomplete condition
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if x + then\n        ()\n", 2);

    // Invalid: missing block after 'then'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if x > 0 then\n    else\n        y = 1\n", 2);

    // Invalid: missing block after 'else'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if x > 0 then\n        y = 1\n    else\n", 2);

    // Invalid: dangling 'else' without 'if'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    else\n        y = 1\n", 2);

    // Invalid: missing condition in 'else if'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if a then\n        ()\n    else if then\n        ()\n", 2);

    printf("  [PASS] test_if_else\n");
}

/**
 * @brief Tests while loops and nested loops
 */
static void test_while_loops(void) {
    // Valid: simple while loop
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    while x > 0 do\n"
                 "        x = x - 1\n", 0);

    // Valid: while loop with multiple statements
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    while i < n do\n"
                 "        val temp = a\n"
                 "        a = b\n"
                 "        b = temp + b\n"
                 "        i = i + 1\n", 0);

    // Valid: while loop with complex boolean condition
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    while !done && (count < 100 || force) do\n"
                 "        count = count + 1\n", 0);

    // Valid: while loop containing if-else
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    while running do\n"
                 "        if check() then\n"
                 "            running = false\n"
                 "        else\n"
                 "            step()\n", 0);

    // Valid: while loop containing if-else with early return
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    while true do\n"
                 "        if done then\n"
                 "            return 0\n"
                 "        else\n"
                 "            step()\n"
                 "    return -1\n", 0);

    // Valid: nested while loops
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    while i < n do\n"
                 "        var j = 0\n"
                 "        while j < m do\n"
                 "            j = j + 1\n"
                 "        i = i + 1\n", 0);

    // Invalid: missing condition
    assert_parse("import ifj26.*\ndef f(): Unit =\n    while do\n        ()\n", 2);

    // Invalid: missing 'do' keyword
    assert_parse("import ifj26.*\ndef f(): Unit =\n    while x > 0\n        ()\n", 2);

    // Invalid: missing newline after 'do'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    while x > 0 do x = x - 1\n", 2);

    // Invalid: incomplete condition in while
    assert_parse("import ifj26.*\ndef f(): Unit =\n    while x < do\n        ()\n", 2);

    // Invalid: missing indented body after while
    assert_parse("import ifj26.*\ndef f(): Unit =\n    while x > 0 do\n", 2);

    printf("  [PASS] test_while_loops\n");
}

/**
 * @brief Tests return statements (empty, with expression, inside control structures)
 */
static void test_return_statements(void) {
    // Valid: bare return without expression (unit return)
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    return\n", 0);

    // Valid: return with literal
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    return 42\n", 0);

    // Valid: return with variable
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    val x = 1\n"
                 "    return x\n", 0);

    // Valid: return with complex expression
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    return a + b * c\n", 0);

    // Valid: return with function call
    assert_parse("import ifj26.*\n"
                 "def f(): String =\n"
                 "    return helper(\"data\")\n", 0);

    // Valid: return with boolean expression
    assert_parse("import ifj26.*\n"
                 "def f(): Boolean =\n"
                 "    return (a > b) && (c < d)\n", 0);

    // Valid: return unit literal
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    return ()\n", 0);

    // Valid: return with terminating semicolon
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    return 42;\n", 0);

    // Valid: return in both branches of if-else
    assert_parse("import ifj26.*\n"
                 "def f(x: Int): Int =\n"
                 "    if x > 0 then\n"
                 "        return x\n"
                 "    else\n"
                 "        return -x\n", 0);

    // Valid: early return in while loop
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    while true do\n"
                 "        return 1\n"
                 "    return 0\n", 0);

    // Invalid: incomplete expression after return
    assert_parse("import ifj26.*\ndef f(): Unit =\n    return +\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    return &&\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    return *\n", 2);

    // Invalid: keyword after return
    assert_parse("import ifj26.*\ndef f(): Unit =\n    return val\n", 2);
    assert_parse("import ifj26.*\ndef f(): Unit =\n    return def\n", 2);

    printf("  [PASS] test_return_statements\n");
}

/**
 * @brief Tests function calls, curried calls, and dot member access
 */
static void test_function_calls_and_member_access(void) {
    // Valid: 0-argument call
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    foo()\n", 0);

    // Valid: 1-argument call
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    foo(42)\n", 0);

    // Valid: multi-argument call with various literal types
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    foo(1, 2.5, \"three\", true, ())\n", 0);

    // Valid: trailing comma in argument list followed by newline
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    foo(1, 2.5,\n"
                 "        )\n", 0);

    // Invalid: trailing comma without newline before ')' in calls
    assert_parse("import ifj26.*\ndef f(): Unit =\n    foo(1, 2, )\n", 2);

    // Valid: curried function call
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    foo(1)(2)(\"abc\")\n", 0);

    // Valid: chained dot member and method calls
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    a.b.c.d()\n"
                 "    a.b().c().d\n", 0);

    // Valid: nested function calls as arguments
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    f1(f2(f3(x)))\n", 0);

    // Valid: expressions as arguments
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    foo(a + b, x * y / z, !flag)\n", 0);

    // Valid: function call as a statement
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    println(\"hello world\")\n", 0);

    // Invalid: unclosed argument list
    assert_parse("import ifj26.*\ndef f(): Unit =\n    foo(1, 2\n", 2);

    // Invalid: missing comma between arguments
    assert_parse("import ifj26.*\ndef f(): Unit =\n    foo(1 2)\n", 2);

    // Invalid: leading comma in argument list
    assert_parse("import ifj26.*\ndef f(): Unit =\n    foo(, 1)\n", 2);

    // Invalid: consecutive commas in arguments
    assert_parse("import ifj26.*\ndef f(): Unit =\n    foo(1,, 2)\n", 2);

    // Invalid: trailing dot without member
    assert_parse("import ifj26.*\ndef f(): Unit =\n    obj.\n", 2);

    // Invalid: dot followed by number
    assert_parse("import ifj26.*\ndef f(): Unit =\n    obj.123\n", 2);

    // Invalid: dot followed by keyword
    assert_parse("import ifj26.*\ndef f(): Unit =\n    obj.val\n", 2);

    printf("  [PASS] test_function_calls_and_member_access\n");
}

/**
 * @brief Tests expressions and precedence parsing (arithmetic, relational, logical, parens)
 */
static void test_expressions(void) {
    // Valid: operator precedence (* and / over + and -)
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    1 + 2 * 3 / 4 - 5\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    2 * 3 + 4 * 5\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    100 / 5 / 2\n", 0);

    // Valid: parentheses overriding precedence
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    (1 + 2) * 3\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    ((a + b) * (c - d)) / ((e + f) * (g - h))\n", 0);

    // Valid: deeply nested parentheses
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    ((((((42))))))\n", 0);

    // Valid: unary plus and minus operators
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    +10 + -5 - -x\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    1 + -2 * -5 / +3\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    -(a + b) * +(c - d) / -e\n", 0);

    // Valid: logical NOT unary operator
    assert_parse("import ifj26.*\n"
                 "def f(): Boolean =\n"
                 "    !flag && !true && !(x < y)\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): Boolean =\n"
                 "    !a == !b\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): Boolean =\n"
                 "    !(!flag)\n", 0);

    // Valid: relational and equality operators
    assert_parse("import ifj26.*\n"
                 "def f(): Boolean =\n"
                 "    a < b && c <= d && e > f && g >= h && x == y && p != q\n", 0);

    // Valid: logical AND / OR precedence
    assert_parse("import ifj26.*\n"
                 "def f(): Boolean =\n"
                 "    a && b || c && d\n", 0);
    assert_parse("import ifj26.*\n"
                 "def f(): Boolean =\n"
                 "    !flag && (x < y || a >= b) && z != 0\n", 0);

    // Valid: string concatenation
    assert_parse("import ifj26.*\n"
                 "def f(): String =\n"
                 "    \"hello \" + name + \"!\"\n", 0);

    // Valid: unit literal inside expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    ()\n", 0);

    // Valid: function calls combined in expressions
    assert_parse("import ifj26.*\n"
                 "def f(): Boolean =\n"
                 "    foo(1, 2) + bar.baz() == 42\n", 0);

    // Invalid: consecutive binary operators
    assert_parse("import ifj26.*\ndef f(): Int =\n    1 + * 2\n", 2);
    assert_parse("import ifj26.*\ndef f(): Int =\n    x / / y\n", 2);
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    a && || b\n", 2);

    // Invalid: missing right operand
    assert_parse("import ifj26.*\ndef f(): Int =\n    1 +\n", 2);
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    a ==\n", 2);
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    x &&\n", 2);

    // Invalid: missing left operand
    assert_parse("import ifj26.*\ndef f(): Int =\n    * 5\n", 2);
    assert_parse("import ifj26.*\ndef f(): Int =\n    / 10\n", 2);

    // Invalid: unmatched opening paren
    assert_parse("import ifj26.*\ndef f(): Int =\n    (1 + 2\n", 2);
    assert_parse("import ifj26.*\ndef f(): Int =\n    ((1 + 2)\n", 2);

    // Invalid: unmatched closing paren
    assert_parse("import ifj26.*\ndef f(): Int =\n    1 + 2)\n", 2);
    assert_parse("import ifj26.*\ndef f(): Int =\n    (1 + 2))\n", 2);

    // Invalid: chained relational operators without logical operator
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    a < b < c\n", 2);
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    x >= y >= z\n", 2);

    // Invalid: chained equality operators without logical operator
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    a == b == c\n", 2);
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    x != y != z\n", 2);

    printf("  [PASS] test_expressions\n");
}

/**
 * @brief Tests FUNEXP extension: function calls within expressions and arbitrary argument expressions
 */
static void test_ext_funexp(void) {
    // Valid: function call inside arithmetic expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val result = 2 * factorial(readInt() + 1)\n", 0);

    // Valid: function calls inside logical and relational expressions
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val b = isValid(x) && !check(y)\n"
                 "    val rel = getCount() > minLimit()\n"
                 "    val eq = foo() == bar()\n", 0);

    // Valid: string concatenation with nested function calls
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = \"Result: \" + toStr(calc(a, b))\n", 0);

    // Valid: deeply nested function calls as arguments
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val r = a(b(c(d(e(1)))))\n", 0);

    // Valid: complex expression arguments with operators and unary signs
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val r = foo(a + b, (c * d) / e, -f, !flag)\n", 0);

    // Valid: unary plus, minus, and NOT on function calls
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val r = -calc(x) + +calc(y)\n"
                 "    val ok = !isReady()\n", 0);

    // Valid: chained member access and method calls
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val r = obj.method().another(a + 1).field\n", 0);

    // Valid: curried function call inside arithmetic expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val r = add(1)(2) + 3\n", 0);

    // Valid: function call in return statement
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    return compute(x, y)\n", 0);

    // Valid: function call in while loop condition
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    while hasNext() do\n"
                 "        val step = 1\n", 0);

    // Valid: multiline call arguments properly indented
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val r = foo(\n"
                 "        x + 1,\n"
                 "        y * 2\n"
                 "        )\n", 0);

    // Valid: trailing comma in call arguments followed by newline
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val r = foo(\n"
                 "        1,\n"
                 "        2,\n"
                 "        )\n", 0);

    // Invalid: trailing comma on same line before ')' in call
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val r = foo(1, 2, )\n", 2);

    // Invalid: leading comma in call argument list
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val r = foo(, 1)\n", 2);

    // Invalid: consecutive commas in call arguments
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val r = foo(1,, 2)\n", 2);

    // Invalid: missing comma between arguments
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val r = foo(1 2)\n", 2);

    // Invalid: unclosed argument list
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val r = foo(1, 2\n", 2);

    // Invalid: incomplete expression after call
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val r = foo(1) +\n", 2);

    // Invalid: missing closing paren before binary operator
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val r = foo(1 + 2\n", 2);

    // Invalid: unclosed curried argument list
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val r = foo(1)(2\n", 2);

    printf("  [PASS] test_ext_funexp\n");
}

/**
 * @brief Tests BOOLTHEN extension: Boolean type, literals, !, &&, ||, and else-if chains
 */
static void test_ext_boolthen(void) {
    // Valid: variable definition with explicit Boolean type
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val flag: Boolean = true\n"
                 "    var cond: Boolean = false\n", 0);

    // Valid: variable definition with inferred Boolean type
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val a = true\n"
                 "    val b = false\n", 0);

    // Valid: function with Boolean parameters and Boolean return type
    assert_parse("import ifj26.*\n"
                 "def test(a: Boolean, b: Boolean): Boolean =\n"
                 "    a && !b\n", 0);

    // Valid: boolean literals in complex expressions
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val x = true && (x > 5) || false\n", 0);

    // Valid: unary NOT operator and double negation
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val x = !flag\n"
                 "    val y = !(!flag)\n"
                 "    val z = !true == false\n", 0);

    // Valid: precedence of NOT over arithmetic and relational operators
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val x = !flag && (a + b * c > 0)\n", 0);

    // Valid: precedence of relational over AND, and AND over OR
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val x = a < b && c <= d || e > f && g == h\n", 0);

    // Valid: boolean equality and inequality comparisons
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val eq = flag == true\n"
                 "    val neq = cond != false\n"
                 "    val b = (a == b) == (c != d)\n", 0);

    // Valid: complex condition in if statement
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if !flag && (x > 0 || y < 0) then\n"
                 "        val a = 1\n"
                 "    else\n"
                 "        val a = 2\n", 0);

    // Valid: complex condition in while loop
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    while !done && (count < 10 || force) do\n"
                 "        val step = 1\n", 0);

    // Valid: short conditional without else
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if x > 0 then\n"
                 "        val a = 1\n", 0);

    // Valid: extended conditional with single else-if
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if x < 0 then\n"
                 "        val s = \"negative\"\n"
                 "    else if x == 0 then\n"
                 "        val s = \"zero\"\n"
                 "    else\n"
                 "        val s = \"positive\"\n", 0);

    // Valid: extended conditional with multiple else-if branches
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if x == 1 then\n"
                 "        val a = 1\n"
                 "    else if x == 2 then\n"
                 "        val a = 2\n"
                 "    else if x == 3 then\n"
                 "        val a = 3\n"
                 "    else\n"
                 "        val a = 4\n", 0);

    // Valid: extended conditional with else-if chains without final else
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if x == 1 then\n"
                 "        val a = 1\n"
                 "    else if x == 2 then\n"
                 "        val a = 2\n", 0);

    // Valid: nested if inside else-if branch
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if a then\n"
                 "        val x = 1\n"
                 "    else if b then\n"
                 "        if c then\n"
                 "            val y = 2\n"
                 "        else\n"
                 "            val y = 3\n", 0);

    // Invalid: chained relational operators without logical operator
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    a < b < c\n", 2);
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    a <= b >= c\n", 2);

    // Invalid: chained equality operators without logical operator
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    a == b == c\n", 2);
    assert_parse("import ifj26.*\ndef f(): Boolean =\n    x != y != z\n", 2);

    // Invalid: missing 'then' keyword in if
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if x > 0\n        val a = 1\n", 2);

    // Invalid: missing condition in if
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if then\n        val a = 1\n", 2);

    // Invalid: missing newline after 'then'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if x > 0 then val a = 1\n", 2);

    // Invalid: else-if missing condition
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if a then\n        val x = 1\n    else if then\n        val x = 2\n", 2);

    // Invalid: else-if missing 'then'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    if a then\n        val x = 1\n    else if b\n        val x = 2\n", 2);

    // Invalid: missing left operand for &&
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = && b\n", 2);

    // Invalid: missing right operand for &&
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = a &&\n", 2);

    // Invalid: missing left operand for ||
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = || b\n", 2);

    // Invalid: missing right operand for ||
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = a ||\n", 2);

    // Invalid: consecutive boolean operators
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = a && || b\n", 2);

    // Invalid: lonely unary not
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = !\n", 2);

    printf("  [PASS] test_ext_boolthen\n");
}

/**
 * @brief Tests INTERPOLATEDS extension: s"..." and s"""...""", $id, ${expr}, $$, escapes
 */
static void test_ext_interpolateds(void) {
    // Valid: simple variable interpolation $id
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"Hello $name!\"\n", 0);

    // Valid: multiple variable interpolations in one string
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"$first and $last\"\n", 0);

    // Valid: expression interpolation ${expr}
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"Sum: ${a + b * c}\"\n", 0);

    // Valid: function call inside expression interpolation
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"Length: ${strLength(s)}\"\n", 0);

    // Valid: nested function calls with string argument in expression interpolation
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"${strLength(subStr(\"abcd\", 1, 2))}\"\n", 0);

    // Valid: escaped dollar sign $$
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"Cost is $$10\"\n", 0);

    // Valid: escaped quote inside single-line interpolated string
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"He said \\\"hello\\\"\"\n", 0);

    // Valid: adjacent dollars and identifiers
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"$$$x\"\n", 0);

    // Valid: adjacent expression interpolations
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"${a}${b}\"\n", 0);

    // Valid: multiline interpolated string s"""..."""
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"\"\"Line 1: $x\n"
                 "Line 2: ${y + 1}\n"
                 "Quotes: \"hello\" and $$\n"
                 "\"\"\"\n", 0);

    // Valid: multiline interpolated string with function call inside ${}
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"\"\"Value is ${foo(x)}\n"
                 "Next line\"\"\"\n", 0);

    // Valid: string concatenation with interpolated strings
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"Prefix: $a\" + s\" Suffix: $b\"\n", 0);

    // Valid: interpolated string as function argument
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    println(s\"Hello, $name!\")\n", 0);

    // Valid: interpolated string in return statement
    assert_parse("import ifj26.*\n"
                 "def f(): String =\n"
                 "    return s\"Code: $code\"\n", 0);

    // Valid: member call on interpolated string
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val len = s\"hello $name\".length()\n", 0);

    // Valid: only interpolation without raw prefix or suffix
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s1 = s\"$x\"\n"
                 "    val s2 = s\"${x}\"\n", 0);

    // Valid: multiline expression inside ${}
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"${\n"
                 "        1 + 2\n"
                 "    }\"\n", 0);

    // Valid: multiline block with variable definitions and expression inside ${}
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"${\n"
                 "        val x = 1\n"
                 "        val y = 2\n"
                 "        x + y\n"
                 "    }\"\n", 0);

    // Valid: block containing control structures inside ${}
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"${\n"
                 "        val a = 10\n"
                 "        if a > 5 then\n"
                 "            println(\"high\")\n"
                 "        else\n"
                 "            println(\"low\")\n"
                 "        a\n"
                 "    }\"\n", 0);

    // Valid: single-line block with statements separated by semicolons inside ${}
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"${ val x = 1; val y = 2; x + y }\"\n", 0);

    // Valid: multiline interpolated string s"""...""" containing a block
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"\"\"Prefix\n"
                 "${\n"
                 "        val x = 5\n"
                 "        x + 1\n"
                 "    }\n"
                 "Suffix\"\"\"\n", 0);

    // Invalid: missing expression inside ${} (empty interpolation)
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"${}\"\n", 2);

    // Invalid: empty block with only newline inside ${}
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"${\n    }\"\n", 2);

    // Invalid: syntax error in variable definition inside interpolation block
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"${\n        val = 1\n    }\"\n", 2);

    // Invalid: syntax error in expression inside interpolation block
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"${\n        1 + * 2\n    }\"\n", 2);

    // Invalid: syntax error (unmatched paren) inside expression interpolation
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"${(x + 1}\"\n", 2);

    // Invalid: syntax error inside expression interpolation
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"${a + * b}\"\n", 2);

    // Invalid: unexpected token after $ in interpolated string (lexical error 1)
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"$.\"\n", 1);

    // Invalid: unclosed expression interpolation without closing quote (lexical error 1)
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"${\"\n", 1);

    // Invalid: unclosed expression interpolation without closing brace and unterminated quote
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"${x + 1\"\n", 1);

    // Invalid: unclosed single-line interpolated string (lexical error 1)
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"unclosed\n", 1);

    // Invalid: unclosed multiline interpolated string (lexical error 1)
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = s\"\"\"unclosed", 1);

    printf("  [PASS] test_ext_interpolateds\n");
}

/**
 * @brief Tests LAMBDAS extension: anonymous functions, higher-order functions, function types
 */
static void test_ext_lambdas(void) {
    // Valid: 0-parameter lambda expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val noop = () => ()\n", 0);

    // Valid: 1-parameter lambda expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val inc = (x: Int) => x + 1\n", 0);

    // Valid: multi-parameter lambda expression
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val add = (a: Int, b: Double, c: String) => ()\n", 0);

    // Valid: lambda with indented block body
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val calc = (x: Int) =>\n"
                 "        val temp = x * 2\n"
                 "        temp + 1\n", 0);

    // Valid: lambda parameter list with trailing comma followed by newline
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val f = (\n"
                 "        x: Int,\n"
                 "        y: Int,\n"
                 "        ) => x + y\n", 0);

    // Valid: lambda passed directly as function argument
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    apply((x: Int) => x * 2, 5)\n", 0);

    // Valid: multiple lambdas passed as function arguments
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    combine((x: Int) => x + 1, (y: Int) => y * 2)\n", 0);

    // Valid: lambda in return statement
    assert_parse("import ifj26.*\n"
                 "def f(): (Int) => Int =\n"
                 "    return (x: Int) => x + 1\n", 0);

    // Valid: nested curried lambdas
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val curried = (x: Int) => (y: Int) => x + y\n", 0);

    // Valid: higher order function accepting function type parameter
    assert_parse("import ifj26.*\n"
                 "def map(f: (Int) => Int, x: Int): Int =\n"
                 "    f(x)\n", 0);

    // Valid: higher order function returning function type
    assert_parse("import ifj26.*\n"
                 "def makeAdder(x: Int): (Int) => Int =\n"
                 "    (y: Int) => x + y\n", 0);

    // Valid: function type in variable definition
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val fn: (Int, Double) => String = (a: Int, b: Double) => \"\"\n", 0);

    // Valid: zero-parameter function type
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val thunk: () => Unit = () => ()\n", 0);

    // Valid: complex nested function types
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val h: ((Int) => Boolean, (Double) => String) => () => Unit = ()\n", 0);

    // Valid: lambda returning unit literal
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val u = () => ()\n", 0);

    // Invalid: untyped lambda parameter
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (x) => x + 1\n", 2);

    // Invalid: mixed typed and untyped parameters
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (x: Int, y) => x + y\n", 2);

    // Invalid: missing arrow '=>'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (x: Int) x + 1\n", 2);

    // Invalid: missing closing paren in lambda parameter list
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (x: Int => x + 1\n", 2);

    // Invalid: missing parameter name
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (: Int) => 42\n", 2);

    // Invalid: missing parameter type
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (x:) => 42\n", 2);

    // Invalid: trailing comma without newline in lambda param list
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (x: Int, ) => x\n", 2);

    // Invalid: empty parameter list with comma
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (,) => 42\n", 2);

    // Invalid: arrow without body at EOF
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val f = (x: Int) =>\n", 2);

    // Invalid: unterminated function type
    assert_parse("import ifj26.*\ndef f(x: (Int) =>): Unit = ()\n", 2);

    // Invalid: function type missing '=>' arrow
    assert_parse("import ifj26.*\ndef f(x: (Int) Int): Unit = ()\n", 2);

    printf("  [PASS] test_ext_lambdas\n");
}

/**
 * @brief Tests EXTKW extension: user-defined extension methods on types
 */
static void test_ext_extkw(void) {
    // Valid: extension on Int with block body
    assert_parse("import ifj26.*\n"
                 "extension (v: Int)\n"
                 "    def square(): Int =\n"
                 "        v * v\n"
                 "    def twice: Int = v * 2\n", 0);

    // Valid: extension on Double
    assert_parse("import ifj26.*\n"
                 "extension (d: Double)\n"
                 "    def negate(): Double = -d\n", 0);

    // Valid: extension on String
    assert_parse("import ifj26.*\n"
                 "extension (s: String)\n"
                 "    def duplicate(): String = s + s\n", 0);

    // Valid: extension on Boolean
    assert_parse("import ifj26.*\n"
                 "extension (b: Boolean)\n"
                 "    def invert(): Boolean = !b\n", 0);

    // Valid: extension on Unit
    assert_parse("import ifj26.*\n"
                 "extension (u: Unit)\n"
                 "    def noop(): Unit = ()\n", 0);

    // Valid: extension on function type
    assert_parse("import ifj26.*\n"
                 "extension (f: (Int) => Int)\n"
                 "    def applyTwice(x: Int): Int = f(f(x))\n", 0);

    // Valid: multiple methods inside a single extension block
    assert_parse("import ifj26.*\n"
                 "extension (x: Int)\n"
                 "    def inc(): Int = x + 1\n"
                 "    def dec(): Int = x - 1\n"
                 "    def mul(factor: Int): Int = x * factor\n", 0);

    // Valid: single-line extension definition
    assert_parse("import ifj26.*\n"
                 "extension (x: Int) def d(): Int = x * 2\n", 0);

    // Valid: multiple extension blocks for different types
    assert_parse("import ifj26.*\n"
                 "extension (s: String)\n"
                 "    def len(): Int = 0\n"
                 "extension (d: Double)\n"
                 "    def neg(): Double = -d\n", 0);

    // Valid: extension method calling another extension method
    assert_parse("import ifj26.*\n"
                 "extension (x: Int)\n"
                 "    def sq(): Int = x * x\n"
                 "    def cube(): Int = x.sq() * x\n", 0);

    // Valid: chained extension method calls
    assert_parse("import ifj26.*\n"
                 "extension (x: Int)\n"
                 "    def inc(): Int = x + 1\n"
                 "    def dec(): Int = x - 1\n"
                 "    def twice: Int = x * 2\n"
                 "def f(): Unit =\n"
                 "    val res = x.inc().dec().twice\n", 0);

    // Valid: extension method taking multiple arguments
    assert_parse("import ifj26.*\n"
                 "extension (x: Int)\n"
                 "    def clamp(low: Int, high: Int): Int = low\n", 0);

    // Valid: curried extension method (with PARAMLISTS)
    assert_parse("import ifj26.*\n"
                 "extension (x: Int)\n"
                 "    def addMulti(y: Int)(z: Int): Int = x + y + z\n", 0);

    // Invalid: missing parentheses around extension parameter
    assert_parse("import ifj26.*\nextension x: Int\n    def f(): Unit = ()\n", 2);

    // Invalid: missing parameter identifier
    assert_parse("import ifj26.*\nextension (: Int)\n    def f(): Unit = ()\n", 2);

    // Invalid: missing colon in extension header
    assert_parse("import ifj26.*\nextension (x Int)\n    def f(): Unit = ()\n", 2);

    // Invalid: missing type in extension header
    assert_parse("import ifj26.*\nextension (x: )\n    def f(): Unit = ()\n", 2);

    // Invalid: unknown type in extension header
    assert_parse("import ifj26.*\nextension (x: Unknown)\n    def f(): Unit = ()\n", 2);

    // Invalid: variable definition inside extension block
    assert_parse("import ifj26.*\nextension (x: Int)\n    val y = 5\n", 2);

    // Invalid: assignment statement inside extension block
    assert_parse("import ifj26.*\nextension (x: Int)\n    x = 1\n", 2);

    // Invalid: expression statement inside extension block
    assert_parse("import ifj26.*\nextension (x: Int)\n    1 + 2\n", 2);

    // Invalid: empty extension block at EOF
    assert_parse("import ifj26.*\nextension (x: Int)\n", 2);

    printf("  [PASS] test_ext_extkw\n");
}

/**
 * @brief Tests PARAMLISTS extension: parameterless functions and multiple parameter lists
 */
static void test_ext_paramlists(void) {
    // Valid: parameterless function definition with return type
    assert_parse("import ifj26.*\n"
                 "def answer: Int = 42\n", 0);

    // Valid: parameterless function definition without return type
    assert_parse("import ifj26.*\n"
                 "def answer = 42\n", 0);

    // Valid: function with single empty parameter list
    assert_parse("import ifj26.*\n"
                 "def empty(): Int = 0\n", 0);

    // Valid: multiple parameter lists (2 lists)
    assert_parse("import ifj26.*\n"
                 "def add(a: Int)(b: Int): Int = a + b\n", 0);

    // Valid: multiple parameter lists (3 lists)
    assert_parse("import ifj26.*\n"
                 "def add3(a: Int)(b: Int)(c: Int): Int = a + b + c\n", 0);

    // Valid: mixed empty and non-empty parameter lists
    assert_parse("import ifj26.*\n"
                 "def offset()(value: Int): Int = value + 1\n", 0);

    // Valid: multiple empty parameter lists
    assert_parse("import ifj26.*\n"
                 "def f()()(): Unit = ()\n", 0);

    // Valid: multi-argument parameter lists in curried function
    assert_parse("import ifj26.*\n"
                 "def compute(a: Int, b: Int)(c: Double, d: Double): Double = 0.0\n", 0);

    // Valid: calling parameterless function
    assert_parse("import ifj26.*\n"
                 "def answer: Int = 42\n"
                 "def f(): Unit =\n"
                 "    val x = answer\n", 0);

    // Valid: calling curried functions
    assert_parse("import ifj26.*\n"
                 "def add(a: Int)(b: Int): Int = a + b\n"
                 "def f(): Unit =\n"
                 "    val sum = add(1)(2)\n", 0);

    // Valid: calling curried function with empty parameter list
    assert_parse("import ifj26.*\n"
                 "def offset()(value: Int): Int = value + 1\n"
                 "def f(): Unit =\n"
                 "    val res = offset()(42)\n", 0);

    // Valid: calling multiple empty parameter lists
    assert_parse("import ifj26.*\n"
                 "def noop()()(): Unit = ()\n"
                 "def f(): Unit =\n"
                 "    noop()()()\n", 0);

    // Valid: curried call in arithmetic expression
    assert_parse("import ifj26.*\n"
                 "def add(a: Int)(b: Int): Int = a + b\n"
                 "def f(): Unit =\n"
                 "    val r = add(1)(2) * 10\n", 0);

    // Valid: curried call as argument to another function
    assert_parse("import ifj26.*\n"
                 "def add(a: Int)(b: Int): Int = a + b\n"
                 "def f(): Unit =\n"
                 "    foo(add(1)(2))\n", 0);

    // Valid: trailing commas across multiple parameter lists followed by newline
    assert_parse("import ifj26.*\n"
                 "def f(\n"
                 "    a: Int,\n"
                 "    )(\n"
                 "    b: String,\n"
                 "    ): Unit = ()\n", 0);

    // Valid: trailing commas in curried calls followed by newline
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    compute(\n"
                 "        1,\n"
                 "        )(\n"
                 "        \"hi\",\n"
                 "        )\n", 0);

    // Valid: curried method in extension block
    assert_parse("import ifj26.*\n"
                 "extension (x: Int)\n"
                 "    def scale(factor: Int)(offset: Int): Int = x * factor + offset\n"
                 "def f(): Unit =\n"
                 "    val res = x.scale(2)(10)\n", 0);

    // Invalid: trailing comma without newline in 1st parameter list
    assert_parse("import ifj26.*\ndef f(a: Int, )(b: Int): Unit = ()\n", 2);

    // Invalid: trailing comma without newline in 2nd parameter list
    assert_parse("import ifj26.*\ndef f(a: Int)(b: Int, ): Unit = ()\n", 2);

    // Invalid: trailing comma without newline in curried call
    assert_parse("import ifj26.*\ndef f(): Unit =\n    compute(1, )(2)\n", 2);

    // Invalid: missing closing paren in 2nd parameter list
    assert_parse("import ifj26.*\ndef f(a: Int)(b: Int: Unit = ()\n", 2);

    // Invalid: missing opening paren in 2nd parameter list
    assert_parse("import ifj26.*\ndef f(a: Int)b: Int): Unit = ()\n", 2);

    // Invalid: parameter list after return type
    assert_parse("import ifj26.*\ndef f(a: Int): Int (b: Int) = ()\n", 2);

    // Invalid: missing comma in curried call
    assert_parse("import ifj26.*\ndef f(): Unit =\n    compute(1 2)(3)\n", 2);

    // Invalid: unclosed 2nd call argument list
    assert_parse("import ifj26.*\ndef f(): Unit =\n    compute(1)(2\n", 2);

    printf("  [PASS] test_ext_paramlists\n");
}

/**
 * @brief Tests combinations of extensions (LAMBDAS, BOOLTHEN, INTERPOLATEDS, FUNEXP, EXTKW, PARAMLISTS)
 */
static void test_ext_combinations(void) {
    // Valid: LAMBDAS + BOOLTHEN (lambda returning boolean condition, used in if)
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val pred: (Int) => Boolean = (x: Int) => x > 0 && !flag\n"
                 "    if pred(10) then\n"
                 "        val r = 1\n", 0);

    // Valid: FUNEXP + BOOLTHEN (nested calls in boolean and relational expressions)
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    if check(foo(1)) && !bar(2) then\n"
                 "        val x = 1\n"
                 "    val b = (f(1) < g(2)) && (h(3) != 0)\n", 0);

    // Valid: INTERPOLATEDS + FUNEXP (nested function calls inside ${})
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"Len: ${strLength(subStr(\"test\", 0, 2))}\"\n", 0);

    // Valid: INTERPOLATEDS + BOOLTHEN (boolean logic inside ${})
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    val s = s\"Status: ${!flag && (x > 0 || y == 0)}\"\n", 0);

    // Valid: PARAMLISTS + LAMBDAS (curried function accepting lambda in 2nd param list)
    assert_parse("import ifj26.*\n"
                 "def applyOp(x: Int)(op: (Int) => Int): Int = op(x)\n"
                 "def f(): Unit =\n"
                 "    val r = applyOp(10)((n: Int) => n * 2)\n", 0);

    // Valid: PARAMLISTS + EXTKW (extension method with multiple parameter lists)
    assert_parse("import ifj26.*\n"
                 "extension (x: Int)\n"
                 "    def combine(y: Int)(z: Int): Int = x + y + z\n"
                 "def f(): Unit =\n"
                 "    val r = x.combine(1)(2)\n", 0);

    // Valid: full integration of all 6 extensions
    assert_parse("import ifj26.*\n"
                 "extension (x: Int)\n"
                 "    def twice: Int = x * 2\n"
                 "    def addAndCheck(y: Int)(threshold: Int): Boolean =\n"
                 "        (x + y) >= threshold\n"
                 "def runTest(msg: String)(fn: (Int) => Boolean): Unit =\n"
                 "    val result = fn(42)\n"
                 "    if result && !flag then\n"
                 "        println(s\"$msg succeeded: ${result}\")\n"
                 "    else\n"
                 "        println(s\"$msg failed\")\n"
                 "@main def main(): Unit =\n"
                 "    val num = 10\n"
                 "    val checkFn: (Int) => Boolean = (v: Int) => v.twice > 15\n"
                 "    runTest(s\"Computation_${num}\")(checkFn)\n", 0);

    printf("  [PASS] test_ext_combinations\n");
}

/**
 * @brief Tests basic and function types across declarations
 */
static void test_data_types(void) {
    // Valid: all basic types used in function types
    assert_parse("import ifj26.*\n"
                 "def f(a: (Int, Double, String, Boolean, Unit) => Unit): Unit = ()\n", 0);

    // Valid: higher order curried function types
    assert_parse("import ifj26.*\n"
                 "def f(g: (Int) => (Int) => Int, h: () => Unit): (Int, Int) => Boolean = ()\n", 0);

    // Valid: function type returning function type
    assert_parse("import ifj26.*\n"
                 "def f(): (() => Unit) => () => Unit = ()\n", 0);

    // Invalid: lowercase primitive type names
    assert_parse("import ifj26.*\ndef f(x: int): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x: double): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x: string): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x: boolean): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x: unit): Unit = ()\n", 2);

    // Invalid: C-style types
    assert_parse("import ifj26.*\ndef f(x: void): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x: char): Unit = ()\n", 2);
    assert_parse("import ifj26.*\ndef f(x: float): Unit = ()\n", 2);

    // Invalid: function type missing '=>' arrow
    assert_parse("import ifj26.*\ndef f(fn: (Int) Int): Unit = ()\n", 2);

    // Invalid: function type missing return type
    assert_parse("import ifj26.*\ndef f(fn: (Int) =>): Unit = ()\n", 2);

    printf("  [PASS] test_data_types\n");
}

/**
 * @brief Tests blocks, comments, whitespace, and semicolons
 */
static void test_blocks_and_whitespace(void) {
    // Valid: comments in various locations
    assert_parse("// Leading comment\n"
                 "import ifj26.*\n"
                 "// Comment between items\n"
                 "/* Multi-line\n"
                 "   block comment */\n"
                 "def f(): Unit =\n"
                 "    // Inside function block\n"
                 "    val a = 1 // Line comment after statement\n"
                 "    /* Nested /* block */ comment */\n"
                 "    val b = 2\n"
                 "    ()\n", 0);

    // Valid: standalone semicolons and statement terminating semicolons
    assert_parse("import ifj26.*\n"
                 "def f(): Unit =\n"
                 "    ;\n"
                 "    val a = 1; val b = 2;\n"
                 "    val c = a + b;\n"
                 "    ;\n", 0);

    // Valid: 5 levels of nested indentation
    assert_parse("import ifj26.*\n"
                 "def deep(): Unit =\n"
                 "    if true then\n"
                 "        while true do\n"
                 "            if false then\n"
                 "                while false do\n"
                 "                    val x = 1\n", 0);

    // Valid: standalone expression returning variable as last statement of block
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    val a = 10\n"
                 "    a\n", 0);

    // Valid: function calls followed by return expression
    assert_parse("import ifj26.*\n"
                 "def f(): Int =\n"
                 "    print(\"computing\")\n"
                 "    val a = 10\n"
                 "    println(\"done\")\n"
                 "    a * 2\n", 0);

    printf("  [PASS] test_blocks_and_whitespace\n");
}

/**
 * @brief Tests complete non-trivial algorithmic programs
 */
static void test_complex_programs(void) {
    // Recursive factorial
    assert_parse("import ifj26.*\n"
                 "def factorial(n: Int): Int =\n"
                 "    if n <= 1 then\n"
                 "        1\n"
                 "    else\n"
                 "        n * factorial(n - 1)\n"
                 "\n"
                 "@main def run(): Unit =\n"
                 "    val res = factorial(5)\n", 0);

    // Iterative GCD (Euclidean algorithm)
    assert_parse("import ifj26.*\n"
                 "def gcd(a: Int, b: Int): Int =\n"
                 "    var x = a\n"
                 "    var y = b\n"
                 "    while y != 0 do\n"
                 "        val temp = y\n"
                 "        y = x - (x / y) * y\n"
                 "        x = temp\n"
                 "    return x\n"
                 "\n"
                 "@main def run(): Unit =\n"
                 "    val g = gcd(48, 18)\n", 0);

    // Extension method pipeline
    assert_parse("import ifj26.*\n"
                 "extension (s: String)\n"
                 "    def duplicate(): String =\n"
                 "        s + s\n"
                 "\n"
                 "@main def run(): Unit =\n"
                 "    val msg = \"Hello\"\n"
                 "    val d = msg.duplicate()\n", 0);

    // Multi-function computation
    assert_parse("import ifj26.*\n"
                 "def add(a: Int, b: Int): Int = a + b\n"
                 "def mul(a: Int, b: Int): Int = a * b\n"
                 "def compute(x: Int, y: Int, z: Int): Int =\n"
                 "    val sum = add(x, y)\n"
                 "    val prod = mul(sum, z)\n"
                 "    if prod > 100 then\n"
                 "        return prod\n"
                 "    else\n"
                 "        return 100\n"
                 "\n"
                 "@main def run(): Unit =\n"
                 "    val res = compute(2, 3, 4)\n", 0);

    printf("  [PASS] test_complex_programs\n");
}

/**
 * @brief Tests that lexical and indentation errors encountered during parsing return exit code 1
 */
static void test_lexical_and_indentation_errors(void) {
    // Lexical error: unknown character '~'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = ~5\n", 1);

    // Lexical error: incomplete bitwise operator '&'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = a & b\n", 1);

    // Lexical error: incomplete bitwise operator '|'
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = a | b\n", 1);

    // Lexical error: unclosed string literal
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val s = \"unclosed\n", 1);

    // Lexical error: malformed integer with leading zero
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val n = 05\n", 1);

    // Lexical error: number with trailing underscore
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val n = 42_\n", 1);

    // Lexical error: unclosed block comment
    assert_parse("import ifj26.*\n/* unclosed\n", 1);

    // Indentation error: tab character used for indentation
    assert_parse("import ifj26.*\ndef f(): Unit =\n\tval x = 1\n", 1);

    // Indentation error: misaligned dedent level
    assert_parse("import ifj26.*\ndef f(): Unit =\n    val x = 1\n  val y = 2\n", 1);

    printf("  [PASS] test_lexical_and_indentation_errors\n");
}

int main(void) {
    test_prologue();
    test_top_level();
    test_function_declarations();
    test_function_bodies();
    test_variable_definitions();
    test_assignments();
    test_if_else();
    test_while_loops();
    test_return_statements();
    test_function_calls_and_member_access();
    test_expressions();
    test_ext_funexp();
    test_ext_boolthen();
    test_ext_interpolateds();
    test_ext_lambdas();
    test_ext_extkw();
    test_ext_paramlists();
    test_ext_combinations();
    test_data_types();
    test_blocks_and_whitespace();
    test_complex_programs();
    test_lexical_and_indentation_errors();

    printf("All parser tests passed successfully.\n");
    return 0;
}
