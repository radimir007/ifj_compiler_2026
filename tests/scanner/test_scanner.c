/**
 * Project: Implementace překladače imperativního jazyka IFJ26
 *
 * @file test_scanner.c
 * @brief Unit tests for the lexical analyzer (scanner)
 *
 * @author Markus Sedmak (xsedmam00)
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
#include "../../src/token.h"

/**
 * @brief (Static) Initializes the scanner with an in-memory string
 * 
 * Uses fmemopen to treat a C string as a readable file stream.
 * 
 * @param sc Pointer to the Scanner structure to initialize
 * @param input The source code string to be analyzed
 * @return FILE* Opened memory stream
 */
static FILE *setup_scanner(Scanner *sc, const char *input) {
    FILE *f = fmemopen((void *)input, strlen(input), "r");
    assert(f != NULL);
    scanner_init(sc, f);
    return f;
}

/**
 * @brief (Static) Cleans up scanner buffer resources and closes the stream
 * 
 * @param sc Pointer to the Scanner structure
 * @param f Opened FILE pointer to close
 */
static void teardown_scanner(Scanner *sc, FILE *f) {
    scanner_buffer_destroy(sc);
    fclose(f);
}

/**
 * @brief Asserts that the given input string triggers a lexical error (exit code 1)
 * 
 * Runs the scanner in a child process to catch the fatal error exit.
 * 
 * @param input The malformed source code string
 */
static void assert_scanner_exit(const char *input, int expected_code) {
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        FILE *devnull = fopen("/dev/null", "w");
        if (devnull) {
            dup2(fileno(devnull), STDERR_FILENO);
            fclose(devnull);
        }
        Scanner sc;
        FILE *f = setup_scanner(&sc, input);
        while (1) {
            Token t = get_next_token(&sc);
            if (t.type == TOK_EOF) break;
            if (t.type == TOK_ID || t.type == TOK_STRING_LIT || t.type == TOK_INTERP_RAW) {
                free(t.attribute.string_val);
            }
        }
        teardown_scanner(&sc, f);
        exit(0);
    }

    int status;
    waitpid(pid, &status, 0);
    assert(WIFEXITED(status));
    if (WEXITSTATUS(status) != expected_code) {
        fprintf(stderr, "assert_scanner_exit failed!\nInput: %s\nExpected: %d, actual: %d\n",
                input, expected_code, WEXITSTATUS(status));
    }
    assert(WEXITSTATUS(status) == expected_code);
}

static void assert_lexical_error(const char *input) {
    assert_scanner_exit(input, 1);
}

static void assert_syntax_error(const char *input) {
    assert_scanner_exit(input, 2);
}

/**
 * @brief Tests recognition of all standard and extension keywords
 */
static void test_keywords(void) {
    const char *input = "def do Double else if import Int return String then Unit val var while Boolean extension true false";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    // List of all expected keyword token types in matching sequence
    TokenType expected[] = {
        TOK_DEF, TOK_DO, TOK_DOUBLE, TOK_ELSE, TOK_IF, TOK_IMPORT,
        TOK_INT, TOK_RETURN, TOK_STRING, TOK_THEN, TOK_UNIT, TOK_VAL,
        TOK_VAR, TOK_WHILE, TOK_BOOLEAN, TOK_EXTENSION, TOK_TRUE, TOK_FALSE,
        TOK_EOF
    };

    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        Token t = get_next_token(&sc);
        assert(t.type == expected[i]);
    }

    teardown_scanner(&sc, f);
    printf("  [PASS] test_keywords\n");
}

/**
 * @brief Tests recognition of various valid identifier patterns
 */
static void test_identifiers(void) {
    const char *input = "foo bar_123 _customId count_ variable defFoo whileLoop";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    // Expected string attributes for each recognized identifier
    const char *expected_names[] = {
        "foo", "bar_123", "_customId", "count_", "variable", "defFoo", "whileLoop"
    };

    for (size_t i = 0; i < sizeof(expected_names) / sizeof(expected_names[0]); i++) {
        Token t = get_next_token(&sc);
        assert(t.type == TOK_ID);
        assert(t.attribute.string_val != NULL);
        assert(strcmp(t.attribute.string_val, expected_names[i]) == 0);
        // Free dynamically allocated attribute
        free(t.attribute.string_val);
    }

    Token eof_tok = get_next_token(&sc);
    assert(eof_tok.type == TOK_EOF);

    teardown_scanner(&sc, f);
    printf("  [PASS] test_identifiers\n");
}

/**
 * @brief Tests integer literals, underscore separators, and unary minus
 */
static void test_integers(void) {
    const char *input = "0 42 1_000_000 987_654_321 -100";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    // 0
    Token t = get_next_token(&sc);
    assert(t.type == TOK_INT_LIT);
    assert(t.attribute.int_val == 0);

    // 42
    t = get_next_token(&sc);
    assert(t.type == TOK_INT_LIT);
    assert(t.attribute.int_val == 42);

    // 1_000_000 (underscores stripped)
    t = get_next_token(&sc);
    assert(t.type == TOK_INT_LIT);
    assert(t.attribute.int_val == 1000000);

    // 987_654_321
    t = get_next_token(&sc);
    assert(t.type == TOK_INT_LIT);
    assert(t.attribute.int_val == 987654321);

    // Negative integer: emitted as TOK_MINUS followed by TOK_INT_LIT
    t = get_next_token(&sc);
    assert(t.type == TOK_MINUS);

    t = get_next_token(&sc);
    assert(t.type == TOK_INT_LIT);
    assert(t.attribute.int_val == 100);

    t = get_next_token(&sc);
    assert(t.type == TOK_EOF);

    teardown_scanner(&sc, f);
    printf("  [PASS] test_integers\n");
}

/**
 * @brief Tests floating-point literals, fractions, exponents, and suffixes
 */
static void test_doubles(void) {
    const char *input = "3.14 0.0 1.5e3 2.0E-2 1e5 0.5d 100.0D 1_000.5_0";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    double expected_values[] = {
        3.14, 0.0, 1500.0, 0.02, 100000.0, 0.5, 100.0, 1000.50
    };

    for (size_t i = 0; i < sizeof(expected_values) / sizeof(expected_values[0]); i++) {
        Token t = get_next_token(&sc);
        assert(t.type == TOK_DOUBLE_LIT);
        // Compare with delta threshold to handle floating-point precision
        double diff = t.attribute.double_val - expected_values[i];
        if (diff < 0) diff = -diff;
        assert(diff < 0.0001);
    }

    Token eof_tok = get_next_token(&sc);
    assert(eof_tok.type == TOK_EOF);

    teardown_scanner(&sc, f);
    printf("  [PASS] test_doubles\n");
}

/**
 * @brief Tests single-line string literals, empty strings, and escape sequences
 */
static void test_strings(void) {
    const char *input = "\"\" \"hello world\" \"a\\nb\\tc\\\"\\\\d\"";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    // Empty string
    Token t = get_next_token(&sc);
    assert(t.type == TOK_STRING_LIT);
    assert(strcmp(t.attribute.string_val, "") == 0);
    free(t.attribute.string_val);

    // Simple string
    t = get_next_token(&sc);
    assert(t.type == TOK_STRING_LIT);
    assert(strcmp(t.attribute.string_val, "hello world") == 0);
    free(t.attribute.string_val);

    // String with escape sequences: newline, tab, quote, backslash
    t = get_next_token(&sc);
    assert(t.type == TOK_STRING_LIT);
    assert(strcmp(t.attribute.string_val, "a\nb\tc\"\\d") == 0);
    free(t.attribute.string_val);

    t = get_next_token(&sc);
    assert(t.type == TOK_EOF);

    teardown_scanner(&sc, f);
    printf("  [PASS] test_strings\n");
}

/**
 * @brief Tests multiline string literals delimited by triple quotes
 */
static void test_multiline_strings(void) {
    const char *input = "\"\"\"line 1\nline 2\"\"\" \"\"\"He said \"hello\"!\"\"\"";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    // Multiline string with literal newline
    Token t = get_next_token(&sc);
    assert(t.type == TOK_STRING_LIT);
    assert(strcmp(t.attribute.string_val, "line 1\nline 2") == 0);
    free(t.attribute.string_val);

    // Multiline string containing unescaped quote characters
    t = get_next_token(&sc);
    assert(t.type == TOK_STRING_LIT);
    assert(strcmp(t.attribute.string_val, "He said \"hello\"!") == 0);
    free(t.attribute.string_val);

    t = get_next_token(&sc);
    assert(t.type == TOK_EOF);

    teardown_scanner(&sc, f);
    printf("  [PASS] test_multiline_strings\n");
}

/**
 * @brief Tests all arithmetic, relational, logical operators and delimiters
 */
static void test_operators_and_delimiters(void) {
    const char *input = "+ - * / == != < <= > >= = => ( ) { } : , ; . ! && ||";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    TokenType expected[] = {
        TOK_PLUS, TOK_MINUS, TOK_STAR, TOK_SLASH,
        TOK_EQ, TOK_NEQ, TOK_LT, TOK_LE, TOK_GT, TOK_GE,
        TOK_ASSIGN, TOK_ARROW,
        TOK_LPAREN, TOK_RPAREN, TOK_LBRACE, TOK_RBRACE,
        TOK_COLON, TOK_COMMA, TOK_SEMICOLON, TOK_DOT,
        TOK_NEG, TOK_AND, TOK_OR,
        TOK_EOF
    };

    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        Token t = get_next_token(&sc);
        assert(t.type == expected[i]);
    }

    teardown_scanner(&sc, f);
    printf("  [PASS] test_operators_and_delimiters\n");
}

/**
 * @brief Tests skipping of line comments, block comments, and nested comments
 */
static void test_comments(void) {
    const char *input = 
        "val a = 1 // line comment\n"
        "/* block comment */\n"
        "val b = 2\n"
        "/* nested /* inner */ block */\n"
        "val c = 3\n";

    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    // First statement: val a = 1
    assert(get_next_token(&sc).type == TOK_VAL);
    Token ta = get_next_token(&sc); assert(ta.type == TOK_ID); free(ta.attribute.string_val);
    assert(get_next_token(&sc).type == TOK_ASSIGN);
    assert(get_next_token(&sc).type == TOK_INT_LIT);
    assert(get_next_token(&sc).type == TOK_NEWLINE);

    // Second statement preceded by block comment line (which emits newline)
    assert(get_next_token(&sc).type == TOK_NEWLINE);
    assert(get_next_token(&sc).type == TOK_VAL);
    Token tb = get_next_token(&sc); assert(tb.type == TOK_ID); free(tb.attribute.string_val);
    assert(get_next_token(&sc).type == TOK_ASSIGN);
    assert(get_next_token(&sc).type == TOK_INT_LIT);
    assert(get_next_token(&sc).type == TOK_NEWLINE);

    // Third statement preceded by nested block comment line
    assert(get_next_token(&sc).type == TOK_NEWLINE);
    assert(get_next_token(&sc).type == TOK_VAL);
    Token tc = get_next_token(&sc); assert(tc.type == TOK_ID); free(tc.attribute.string_val);
    assert(get_next_token(&sc).type == TOK_ASSIGN);
    assert(get_next_token(&sc).type == TOK_INT_LIT);
    assert(get_next_token(&sc).type == TOK_NEWLINE);

    assert(get_next_token(&sc).type == TOK_EOF);

    teardown_scanner(&sc, f);
    printf("  [PASS] test_comments\n");
}

/**
 * @brief Tests indentation analysis, emitting TOK_INDENT, TOK_DEDENT, and newlines
 */
static void test_indentation(void) {
    const char *input =
        "def foo(): Unit =\n"
        "    val x = 1\n"
        "        // indented comment does not change block level\n"
        "   // unaligned comment is also ignored\n"
        "    val y = 2\n"
        "val z = 3\n";

    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    // Outer function header: def foo(): Unit =
    assert(get_next_token(&sc).type == TOK_DEF);
    Token t1 = get_next_token(&sc); assert(t1.type == TOK_ID); free(t1.attribute.string_val);
    assert(get_next_token(&sc).type == TOK_LPAREN);
    assert(get_next_token(&sc).type == TOK_RPAREN);
    assert(get_next_token(&sc).type == TOK_COLON);
    assert(get_next_token(&sc).type == TOK_UNIT);
    assert(get_next_token(&sc).type == TOK_ASSIGN);
    assert(get_next_token(&sc).type == TOK_NEWLINE);

    // Indented block body (4 spaces): emits TOK_INDENT then first statement
    assert(get_next_token(&sc).type == TOK_INDENT);
    assert(get_next_token(&sc).type == TOK_VAL);
    Token t2 = get_next_token(&sc); assert(t2.type == TOK_ID); free(t2.attribute.string_val);
    assert(get_next_token(&sc).type == TOK_ASSIGN);
    assert(get_next_token(&sc).type == TOK_INT_LIT);
    assert(get_next_token(&sc).type == TOK_NEWLINE);

    // Same indentation level continues
    assert(get_next_token(&sc).type == TOK_VAL);
    Token t3 = get_next_token(&sc); assert(t3.type == TOK_ID); free(t3.attribute.string_val);
    assert(get_next_token(&sc).type == TOK_ASSIGN);
    assert(get_next_token(&sc).type == TOK_INT_LIT);
    assert(get_next_token(&sc).type == TOK_NEWLINE);

    // Dedented line back to base level: emits TOK_DEDENT
    assert(get_next_token(&sc).type == TOK_DEDENT);
    assert(get_next_token(&sc).type == TOK_VAL);
    Token t4 = get_next_token(&sc); assert(t4.type == TOK_ID); free(t4.attribute.string_val);
    assert(get_next_token(&sc).type == TOK_ASSIGN);
    assert(get_next_token(&sc).type == TOK_INT_LIT);
    assert(get_next_token(&sc).type == TOK_NEWLINE);

    assert(get_next_token(&sc).type == TOK_EOF);

    teardown_scanner(&sc, f);
    printf("  [PASS] test_indentation\n");
}

/**
 * @brief Tests string interpolation with variables, expressions, and escaped dollars
 */
static void test_interpolation(void) {
    const char *input = "s\"Hello, $name!\" s\"Expr: ${a + 1}\" s\"Cost: $$50\"";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    // Case 1: Simple variable interpolation s"Hello, $name!"
    assert(get_next_token(&sc).type == TOK_INTERP_START);
    Token t_raw1 = get_next_token(&sc);
    assert(t_raw1.type == TOK_INTERP_RAW);
    assert(strcmp(t_raw1.attribute.string_val, "Hello, ") == 0);
    free(t_raw1.attribute.string_val);

    assert(get_next_token(&sc).type == TOK_DOLLAR);
    Token t_id1 = get_next_token(&sc);
    assert(t_id1.type == TOK_ID);
    assert(strcmp(t_id1.attribute.string_val, "name") == 0);
    free(t_id1.attribute.string_val);

    Token t_raw2 = get_next_token(&sc);
    assert(t_raw2.type == TOK_INTERP_RAW);
    assert(strcmp(t_raw2.attribute.string_val, "!") == 0);
    free(t_raw2.attribute.string_val);

    assert(get_next_token(&sc).type == TOK_INTERP_END);

    // Case 2: Expression block interpolation s"Expr: ${a + 1}"
    assert(get_next_token(&sc).type == TOK_INTERP_START);
    Token t_raw3 = get_next_token(&sc);
    assert(t_raw3.type == TOK_INTERP_RAW);
    assert(strcmp(t_raw3.attribute.string_val, "Expr: ") == 0);
    free(t_raw3.attribute.string_val);

    assert(get_next_token(&sc).type == TOK_LBRACE);
    Token t_id2 = get_next_token(&sc);
    assert(t_id2.type == TOK_ID);
    assert(strcmp(t_id2.attribute.string_val, "a") == 0);
    free(t_id2.attribute.string_val);

    assert(get_next_token(&sc).type == TOK_PLUS);
    assert(get_next_token(&sc).type == TOK_INT_LIT);
    assert(get_next_token(&sc).type == TOK_RBRACE);
    assert(get_next_token(&sc).type == TOK_INTERP_END);

    // Case 3: Escaped dollar sign s"Cost: $$50"
    assert(get_next_token(&sc).type == TOK_INTERP_START);
    Token t_raw4 = get_next_token(&sc);
    assert(t_raw4.type == TOK_INTERP_RAW);
    assert(strcmp(t_raw4.attribute.string_val, "Cost: ") == 0);
    free(t_raw4.attribute.string_val);

    Token t_raw5 = get_next_token(&sc);
    assert(t_raw5.type == TOK_INTERP_RAW);
    assert(strcmp(t_raw5.attribute.string_val, "$50") == 0);
    free(t_raw5.attribute.string_val);

    assert(get_next_token(&sc).type == TOK_INTERP_END);

    assert(get_next_token(&sc).type == TOK_EOF);

    teardown_scanner(&sc, f);
    printf("  [PASS] test_interpolation\n");
}

/**
 * @brief Tests detection of lexical errors (invalid numbers, strings, characters, indentation)
 */
static void test_invalid_inputs(void) {
    // 1. Invalid numeric literals
    assert_lexical_error("05");
    assert_lexical_error("1__0");
    assert_lexical_error("42_");
    assert_lexical_error("3.14_");
    assert_lexical_error("1e");
    assert_lexical_error("1e+");
    assert_lexical_error("3.14f");
    assert_syntax_error("42xyz");

    // 2. Invalid string literals
    assert_lexical_error("\"unclosed string");
    assert_lexical_error("\"invalid \\x escape\"");
    assert_lexical_error("\"\"\"unclosed multiline string");

    // 3. Underscore alone as identifier
    {
        Scanner sc;
        FILE *f = setup_scanner(&sc, "val _ = 5");
        assert(get_next_token(&sc).type == TOK_VAL);
        assert(get_next_token(&sc).type == TOK_UNDERSCORE);
        assert(get_next_token(&sc).type == TOK_ASSIGN);
        assert(get_next_token(&sc).type == TOK_INT_LIT);
        assert(get_next_token(&sc).type == TOK_EOF);
        teardown_scanner(&sc, f);
    }

    // 4. Invalid comments
    assert_lexical_error("/* unclosed comment");
    assert_lexical_error("/* multiline\ncomment */ invalid_trailing_char");

    // 5. Invalid indentation
    assert_lexical_error("\tval x = 1");
    assert_lexical_error("def foo():\n    val x = 1\n  val y = 2\n");

    // 6. Unknown characters and incomplete operators
    assert_lexical_error("val x = ~5");
    assert_lexical_error("val x = a & b");
    assert_lexical_error("val x = a | b");

    // 7. Invalid string interpolation
    assert_lexical_error("s\"hello $ \"");
    assert_lexical_error("s\"unclosed interp");

    // 8. Invalid numeric suffixes after d/D and tab indentation before code
    assert_syntax_error("3.14do");
    assert_syntax_error("10d_1");
    assert_syntax_error("1.5dd");
    assert_lexical_error("  \tval x = 1\n");

    // 9. Invalid indentation inside parentheses and invalid multiline block comment
    assert_syntax_error("val x = (\n1 + 2\n)\n");
    assert_syntax_error("def foo(): Unit =\n    val x = (\n    1 + 2\n    )\n");
    assert_lexical_error("val x = (1 + /* multi\n    line */ 2)\n");

    printf("  [PASS] test_invalid_inputs\n");
}

/**
 * @brief Tests multiline expressions and comments inside parentheses
 */
static void test_multiline_parentheses(void) {
    // Valid multiline expression at top level
    const char *input1 =
        "val x = (\n"
        "    1 + 2\n"
        "    )\n";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input1);

    TokenType expected1[] = {
        TOK_VAL, TOK_ID, TOK_ASSIGN, TOK_LPAREN,
        TOK_INT_LIT, TOK_PLUS, TOK_INT_LIT, TOK_RPAREN,
        TOK_NEWLINE, TOK_EOF
    };
    for (size_t i = 0; i < sizeof(expected1) / sizeof(expected1[0]); i++) {
        Token t = get_next_token(&sc);
        assert(t.type == expected1[i]);
        if (t.type == TOK_ID) free(t.attribute.string_val);
    }
    teardown_scanner(&sc, f);

    // Valid multiline parentheses inside an indented block with comments
    const char *input2 =
        "def foo(): Unit =\n"
        "    val x = (\n"
        "        // comment inside parens\n"
        "        1 + /* multi\n"
        "        line */\n"
        "        2\n"
        "        )\n";
    f = setup_scanner(&sc, input2);

    TokenType expected2[] = {
        TOK_DEF, TOK_ID, TOK_LPAREN, TOK_RPAREN, TOK_COLON, TOK_UNIT, TOK_ASSIGN, TOK_NEWLINE,
        TOK_INDENT,
        TOK_VAL, TOK_ID, TOK_ASSIGN, TOK_LPAREN,
        TOK_INT_LIT, TOK_PLUS, TOK_INT_LIT, TOK_RPAREN, TOK_NEWLINE,
        TOK_DEDENT, TOK_EOF
    };
    for (size_t i = 0; i < sizeof(expected2) / sizeof(expected2[0]); i++) {
        Token t = get_next_token(&sc);
        assert(t.type == expected2[i]);
        if (t.type == TOK_ID) free(t.attribute.string_val);
    }
    teardown_scanner(&sc, f);

    printf("  [PASS] test_multiline_parentheses\n");
}

/**
 * @brief Tests block comment lines, whitespace-only lines with tabs, and EOF position
 */
static void test_edge_cases(void) {
    // Comment-only lines and whitespace-only line with tab inside block
    const char *input =
        "def foo(): Unit =\n"
        "    val x = 1\n"
        "/* ignored col 0 */\n"
        "  /* ignored 2 spaces */ /* second */\n"
        "/* ignored\n"
        "   multiline */\n"
        "\t   \n"
        "    /* inline */ val y = 2\n";
    Scanner sc;
    FILE *f = setup_scanner(&sc, input);

    TokenType expected[] = {
        TOK_DEF, TOK_ID, TOK_LPAREN, TOK_RPAREN, TOK_COLON, TOK_UNIT, TOK_ASSIGN, TOK_NEWLINE,
        TOK_INDENT,
        TOK_VAL, TOK_ID, TOK_ASSIGN, TOK_INT_LIT, TOK_NEWLINE,
        TOK_NEWLINE,
        TOK_NEWLINE,
        TOK_NEWLINE,
        TOK_VAL, TOK_ID, TOK_ASSIGN, TOK_INT_LIT, TOK_NEWLINE,
        TOK_DEDENT, TOK_EOF
    };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        Token t = get_next_token(&sc);
        assert(t.type == expected[i]);
        if (t.type == TOK_ID) free(t.attribute.string_val);
    }
    teardown_scanner(&sc, f);

    // Empty input must have initialized EOF line and col
    f = setup_scanner(&sc, "");
    Token eof_tok = get_next_token(&sc);
    assert(eof_tok.type == TOK_EOF);
    assert(eof_tok.line == 1);
    assert(eof_tok.col == 1);
    teardown_scanner(&sc, f);

    // Double with 'd' suffix followed by dot operator
    f = setup_scanner(&sc, "3.14d.toInt");
    Token td = get_next_token(&sc);
    assert(td.type == TOK_DOUBLE_LIT);
    assert(get_next_token(&sc).type == TOK_DOT);
    Token tid = get_next_token(&sc);
    assert(tid.type == TOK_ID && strcmp(tid.attribute.string_val, "toInt") == 0);
    free(tid.attribute.string_val);
    assert(get_next_token(&sc).type == TOK_EOF);
    teardown_scanner(&sc, f);

    // Keyword after '$' in interpolated string should not become TOK_ID
    f = setup_scanner(&sc, "s\"$if\"");
    assert(get_next_token(&sc).type == TOK_INTERP_START);
    assert(get_next_token(&sc).type == TOK_DOLLAR);
    assert(get_next_token(&sc).type == TOK_IF);
    assert(get_next_token(&sc).type == TOK_INTERP_END);
    assert(get_next_token(&sc).type == TOK_EOF);
    teardown_scanner(&sc, f);

    printf("  [PASS] test_edge_cases\n");
}

int main(void) {
    test_keywords();
    test_identifiers();
    test_integers();
    test_doubles();
    test_strings();
    test_multiline_strings();
    test_operators_and_delimiters();
    test_comments();
    test_indentation();
    test_interpolation();
    test_multiline_parentheses();
    test_edge_cases();
    test_invalid_inputs();

    printf("All scanner tests passed successfully.\n");

    return 0;
}