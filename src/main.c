#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "apc.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define APC_ISATTY(f) _isatty(_fileno(f))
#else
#include <unistd.h>
#define APC_ISATTY(f) isatty(fileno(f))
#endif

#define APC_MAX_SCALE 100000UL

typedef enum {
    OP_NONE = 0,
    OP_ADD,
    OP_SUB,
    OP_MUL,
    OP_DIV,
    OP_INT_DIV,
    OP_MOD,
    OP_POW
} ApcOp;

static void print_usage(FILE *out, const char *prog)
{
    fprintf(out,
            "Arbitrary Precision Calculator (APC) v%s\n"
            "\n"
            "Usage:\n"
            "  %s [OPTIONS] <num1> <op> <num2>\n"
            "  %s [OPTIONS] \"<num1> <op> <num2>\"\n"
            "  %s [OPTIONS]                         (interactive / stdin mode)\n"
            "\n"
            "Operators:\n"
            "  +           Addition\n"
            "  -           Subtraction\n"
            "  *, x, X     Multiplication (quote '*' in shell or use 'x')\n"
            "  /           Division (up to <scale> fractional digits)\n"
            "  //          Integer (truncating) division\n"
            "  %%           Modulus (remainder)\n"
            "  ^           Exponentiation (integer exponents)\n"
            "\n"
            "Options:\n"
            "  -s, --scale <N>   Decimal precision for division (default: %d, max: %lu)\n"
            "  --debug           Print internal doubly linked list chunks to stderr\n"
            "  -h, --help        Show this help message\n"
            "  -v, --version     Show version information\n"
            "\n"
            "Examples:\n"
            "  %s 762345678911232344455522 + 119835485936279949364\n"
            "  %s 762345678911232344455522 '*' 119835485936279949364\n"
            "  %s 762345678911232344455522 / 119835485936279949364\n"
            "  %s -s 0 723489682365828683261324790262851045214441399101 / 801038018301830183030138381811\n"
            "  %s 123456 ^ 123\n",
            APC_VERSION, prog, prog, prog, APC_DEFAULT_SCALE, APC_MAX_SCALE,
            prog, prog, prog, prog, prog);
}

static void print_repl_help(void)
{
    printf("Commands & Expressions:\n"
           "  <num1> <op> <num2>   Evaluate expression (+, -, *, x, /, //, %%, ^)\n"
           "  scale [N]            Show or set division decimal precision (0..%lu)\n"
           "  debug [on|off]       Toggle internal doubly linked list dump\n"
           "  help                 Show this help\n"
           "  quit / exit          Exit calculator\n",
           APC_MAX_SCALE);
}

static ApcOp parse_op_token(const char *tok)
{
    if (!tok || tok[0] == '\0') {
        return OP_NONE;
    }
    if (strcmp(tok, "+") == 0) {
        return OP_ADD;
    }
    if (strcmp(tok, "-") == 0) {
        return OP_SUB;
    }
    if (strcmp(tok, "*") == 0 || strcmp(tok, "x") == 0 || strcmp(tok, "X") == 0) {
        return OP_MUL;
    }
    if (strcmp(tok, "/") == 0) {
        return OP_DIV;
    }
    if (strcmp(tok, "//") == 0) {
        return OP_INT_DIV;
    }
    if (strcmp(tok, "%") == 0) {
        return OP_MOD;
    }
    if (strcmp(tok, "^") == 0) {
        return OP_POW;
    }
    return OP_NONE;
}

static bool parse_scale_value(const char *s, size_t *out)
{
    if (!s || *s == '\0') {
        return false;
    }
    while (isspace((unsigned char)*s)) {
        s++;
    }
    if (*s == '\0' || *s == '-' || *s == '+') {
        return false;
    }
    char *end = NULL;
    errno = 0;
    unsigned long val = strtoul(s, &end, 10);
    if (errno != 0 || end == s) {
        return false;
    }
    while (*end != '\0') {
        if (!isspace((unsigned char)*end)) {
            return false;
        }
        end++;
    }
    if (val > APC_MAX_SCALE) {
        return false;
    }
    *out = (size_t)val;
    return true;
}

static bool looks_like_negative_number(const char *arg)
{
    if (!arg || arg[0] != '-') {
        return false;
    }
    if (isdigit((unsigned char)arg[1])) {
        return true;
    }
    if (arg[1] == '.' && isdigit((unsigned char)arg[2])) {
        return true;
    }
    return false;
}

/*
 * Dynamically read a full line of arbitrary length from fp.
 * Strips trailing '\n' / '\r'. Returns NULL on EOF with no chars read or OOM.
 */
static char *read_dynamic_line(FILE *fp)
{
    size_t cap = 256;
    size_t len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        return NULL;
    }

    int ch;
    while ((ch = fgetc(fp)) != EOF) {
        if (ch == '\n') {
            break;
        }
        if (len + 1 >= cap) {
            size_t new_cap = cap * 2;
            char *next = (char *)realloc(buf, new_cap);
            if (!next) {
                free(buf);
                return NULL;
            }
            buf = next;
            cap = new_cap;
        }
        buf[len++] = (char)ch;
    }

    if (ch == EOF && len == 0) {
        free(buf);
        return NULL;
    }

    if (len > 0 && buf[len - 1] == '\r') {
        len--;
    }
    buf[len] = '\0';
    return buf;
}

/*
 * Parse "<num1> <op> <num2>" from an arbitrary-length line.
 * Handles optional whitespace and unary signs (e.g. "-5--3", "10//3", "1.5*-2").
 * Allocates num1_out and num2_out on success (caller must free both).
 */
static bool parse_expression(const char *line, char **num1_out, ApcOp *op_out, char **num2_out)
{
    const char *p = line;
    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }

    /* Scan operand 1 */
    const char *n1_start = p;
    if (*p == '+' || *p == '-') {
        p++;
    }
    bool has_digit1 = false;
    bool has_dot1 = false;
    while (*p != '\0') {
        if (isdigit((unsigned char)*p)) {
            has_digit1 = true;
            p++;
        } else if (*p == '.' && !has_dot1) {
            has_dot1 = true;
            p++;
        } else {
            break;
        }
    }
    const char *n1_end = p;
    if (!has_digit1) {
        return false;
    }

    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }

    /* Scan operator */
    ApcOp op = OP_NONE;
    if (p[0] == '/' && p[1] == '/') {
        op = OP_INT_DIV;
        p += 2;
    } else if (*p == '+') {
        op = OP_ADD;
        p++;
    } else if (*p == '-') {
        op = OP_SUB;
        p++;
    } else if (*p == '*' || *p == 'x' || *p == 'X') {
        op = OP_MUL;
        p++;
    } else if (*p == '/') {
        op = OP_DIV;
        p++;
    } else if (*p == '%') {
        op = OP_MOD;
        p++;
    } else if (*p == '^') {
        op = OP_POW;
        p++;
    } else {
        return false;
    }

    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }

    /* Scan operand 2 */
    const char *n2_start = p;
    if (*p == '+' || *p == '-') {
        p++;
    }
    bool has_digit2 = false;
    bool has_dot2 = false;
    while (*p != '\0') {
        if (isdigit((unsigned char)*p)) {
            has_digit2 = true;
            p++;
        } else if (*p == '.' && !has_dot2) {
            has_dot2 = true;
            p++;
        } else {
            break;
        }
    }
    const char *n2_end = p;
    if (!has_digit2) {
        return false;
    }

    /* Ensure no trailing garbage */
    while (*p != '\0') {
        if (!isspace((unsigned char)*p)) {
            return false;
        }
        p++;
    }

    size_t len1 = (size_t)(n1_end - n1_start);
    size_t len2 = (size_t)(n2_end - n2_start);

    char *s1 = (char *)malloc(len1 + 1);
    char *s2 = (char *)malloc(len2 + 1);
    if (!s1 || !s2) {
        free(s1);
        free(s2);
        return false;
    }
    memcpy(s1, n1_start, len1);
    s1[len1] = '\0';
    memcpy(s2, n2_start, len2);
    s2[len2] = '\0';

    *num1_out = s1;
    *op_out = op;
    *num2_out = s2;
    return true;
}

static int evaluate_and_print(const char *s1, ApcOp op, const char *s2,
                              size_t scale, bool debug)
{
    BigNum a, b, res;
    bignum_init(&a);
    bignum_init(&b);
    bignum_init(&res);

    ApcStatus st = bignum_from_string(s1, &a);
    if (st != APC_OK) {
        fprintf(stderr, "Error: invalid first operand '%s' (%s)\n", s1, apc_strerror(st));
        return 1;
    }

    st = bignum_from_string(s2, &b);
    if (st != APC_OK) {
        fprintf(stderr, "Error: invalid second operand '%s' (%s)\n", s2, apc_strerror(st));
        bignum_free(&a);
        return 1;
    }

    if (debug) {
        fprintf(stderr, "[debug] Operand 1: ");
        bignum_print_debug(&a, stderr);
        fprintf(stderr, "[debug] Operand 2: ");
        bignum_print_debug(&b, stderr);
    }

    switch (op) {
    case OP_ADD:
        st = apc_add(&a, &b, &res);
        break;
    case OP_SUB:
        st = apc_sub(&a, &b, &res);
        break;
    case OP_MUL:
        st = apc_mul(&a, &b, &res);
        break;
    case OP_DIV:
        st = apc_div(&a, &b, scale, &res);
        break;
    case OP_INT_DIV:
        st = apc_int_div(&a, &b, &res);
        break;
    case OP_MOD:
        st = apc_mod(&a, &b, &res);
        break;
    case OP_POW:
        st = apc_pow(&a, &b, scale, &res);
        break;
    default:
        st = APC_ERR_INVALID_INPUT;
        break;
    }

    if (st != APC_OK) {
        fprintf(stderr, "Error: %s\n", apc_strerror(st));
        bignum_free(&a);
        bignum_free(&b);
        bignum_free(&res);
        return 1;
    }

    if (debug) {
        fprintf(stderr, "[debug] Result   : ");
        bignum_print_debug(&res, stderr);
    }

    char *out = bignum_to_string(&res);
    if (!out) {
        fprintf(stderr, "Error: %s\n", apc_strerror(APC_ERR_MEMORY));
        bignum_free(&a);
        bignum_free(&b);
        bignum_free(&res);
        return 1;
    }

    printf("%s\n", out);
    free(out);
    bignum_free(&a);
    bignum_free(&b);
    bignum_free(&res);
    return 0;
}

static int run_repl(size_t scale, bool debug)
{
    bool interactive = APC_ISATTY(stdin) != 0;
    if (interactive) {
        printf("Arbitrary Precision Calculator (APC) v%s\n", APC_VERSION);
        printf("Type an expression (e.g. 123456 ^ 123), 'help', or 'quit'.\n");
    }

    int last_status = 0;
    for (;;) {
        if (interactive) {
            printf("apc> ");
            fflush(stdout);
        }

        char *line = read_dynamic_line(stdin);
        if (!line) {
            if (interactive) {
                printf("\n");
            }
            break;
        }

        /* Trim leading spaces for command matching */
        char *p = line;
        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }
        /* Trim trailing spaces */
        size_t plen = strlen(p);
        while (plen > 0 && isspace((unsigned char)p[plen - 1])) {
            p[--plen] = '\0';
        }

        if (plen == 0 || p[0] == '#') {
            free(line);
            continue;
        }

        if (strcmp(p, "quit") == 0 || strcmp(p, "exit") == 0 || strcmp(p, "q") == 0) {
            free(line);
            break;
        }
        if (strcmp(p, "help") == 0 || strcmp(p, "?") == 0) {
            print_repl_help();
            free(line);
            continue;
        }
        if (strncmp(p, "scale", 5) == 0 && (p[5] == '\0' || p[5] == '=' || isspace((unsigned char)p[5]))) {
            const char *arg = p + 5;
            while (*arg == '=' || isspace((unsigned char)*arg)) {
                arg++;
            }
            if (*arg == '\0') {
                printf("scale = %zu\n", scale);
            } else {
                size_t new_scale = 0;
                if (parse_scale_value(arg, &new_scale)) {
                    scale = new_scale;
                    if (interactive) {
                        printf("scale = %zu\n", scale);
                    }
                } else {
                    fprintf(stderr, "Error: invalid scale '%s' (must be 0..%lu)\n",
                            arg, APC_MAX_SCALE);
                    last_status = 1;
                }
            }
            free(line);
            continue;
        }
        if (strncmp(p, "debug", 5) == 0 && (p[5] == '\0' || isspace((unsigned char)p[5]))) {
            const char *arg = p + 5;
            while (isspace((unsigned char)*arg)) {
                arg++;
            }
            if (*arg == '\0') {
                debug = !debug;
            } else if (strcmp(arg, "on") == 0 || strcmp(arg, "1") == 0) {
                debug = true;
            } else if (strcmp(arg, "off") == 0 || strcmp(arg, "0") == 0) {
                debug = false;
            } else {
                fprintf(stderr, "Error: use 'debug on' or 'debug off'\n");
                free(line);
                continue;
            }
            if (interactive) {
                printf("debug = %s\n", debug ? "on" : "off");
            }
            free(line);
            continue;
        }

        char *s1 = NULL;
        char *s2 = NULL;
        ApcOp op = OP_NONE;
        if (!parse_expression(p, &s1, &op, &s2)) {
            fprintf(stderr, "Error: invalid expression. Expected: <num1> <op> <num2>\n");
            last_status = 1;
            free(line);
            continue;
        }

        last_status = evaluate_and_print(s1, op, s2, scale, debug);
        free(s1);
        free(s2);
        free(line);
    }

    return last_status;
}

int main(int argc, char *argv[])
{
    size_t scale = APC_DEFAULT_SCALE;
    bool debug = false;
    bool end_of_opts = false;

    const char *pos_args[4];
    int pos_count = 0;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (!end_of_opts && strcmp(arg, "--") == 0) {
            end_of_opts = true;
            continue;
        }

        if (!end_of_opts && arg[0] == '-' && arg[1] != '\0' && !looks_like_negative_number(arg)) {
            if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
                print_usage(stdout, argv[0]);
                return 0;
            }
            if (strcmp(arg, "-v") == 0 || strcmp(arg, "--version") == 0) {
                printf("apc %s\n", APC_VERSION);
                return 0;
            }
            if (strcmp(arg, "--debug") == 0) {
                debug = true;
                continue;
            }
            if (strcmp(arg, "-s") == 0 || strcmp(arg, "--scale") == 0) {
                if (i + 1 >= argc || !parse_scale_value(argv[++i], &scale)) {
                    fprintf(stderr, "Error: invalid value for %s (must be 0..%lu)\n",
                            arg, APC_MAX_SCALE);
                    return 1;
                }
                continue;
            }
            if (strncmp(arg, "--scale=", 8) == 0) {
                if (!parse_scale_value(arg + 8, &scale)) {
                    fprintf(stderr, "Error: invalid scale '%s' (must be 0..%lu)\n",
                            arg + 8, APC_MAX_SCALE);
                    return 1;
                }
                continue;
            }
            if (strncmp(arg, "-s=", 3) == 0) {
                if (!parse_scale_value(arg + 3, &scale)) {
                    fprintf(stderr, "Error: invalid scale '%s' (must be 0..%lu)\n",
                            arg + 3, APC_MAX_SCALE);
                    return 1;
                }
                continue;
            }
            fprintf(stderr, "Error: unknown option '%s'. Try '%s --help'.\n", arg, argv[0]);
            return 1;
        }

        if (pos_count < 4) {
            pos_args[pos_count++] = arg;
        } else {
            fprintf(stderr, "Error: too many arguments. Try '%s --help'.\n", argv[0]);
            return 1;
        }
    }

    if (pos_count == 0) {
        return run_repl(scale, debug);
    }

    if (pos_count == 1) {
        char *s1 = NULL;
        char *s2 = NULL;
        ApcOp op = OP_NONE;
        if (!parse_expression(pos_args[0], &s1, &op, &s2)) {
            fprintf(stderr, "Error: invalid expression '%s'. Expected: \"<num1> <op> <num2>\"\n",
                    pos_args[0]);
            return 1;
        }
        int rc = evaluate_and_print(s1, op, s2, scale, debug);
        free(s1);
        free(s2);
        return rc;
    }

    if (pos_count == 3) {
        ApcOp op = parse_op_token(pos_args[1]);
        if (op == OP_NONE) {
            fprintf(stderr, "Error: unsupported operator '%s'. Supported: +, -, *, x, /, //, %%, ^\n",
                    pos_args[1]);
            return 1;
        }
        return evaluate_and_print(pos_args[0], op, pos_args[2], scale, debug);
    }

    fprintf(stderr, "Error: expected <num1> <op> <num2> or a quoted expression. Try '%s --help'.\n",
            argv[0]);
    return 1;
}
