#ifndef APC_H
#define APC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/*
 * ============================================================================
 * Arbitrary Precision Calculator (APC) - Public Header
 * ============================================================================
 * Represents arbitrarily large signed integers and decimal numbers using
 * doubly linked lists stored in base 10000 (4 decimal digits per node).
 * ============================================================================
 */

#define APC_VERSION "1.0.0"

/* Base 10000 representation: each Dlist node holds 0..9999 (4 digits) */
#define APC_BASE 10000
#define APC_BASE_DIGITS 4

/* Default decimal precision (fractional digits) for division */
#define APC_DEFAULT_SCALE 20

/* Safety limit on estimated result digits for exponentiation (1,000,000 digits) */
#define APC_MAX_POW_DIGITS 1000000ULL

/* Return status codes */
typedef enum {
    APC_OK = 0,
    APC_ERR_MEMORY = -1,
    APC_ERR_INVALID_INPUT = -2,
    APC_ERR_DIV_BY_ZERO = -3,
    APC_ERR_NON_INT_EXP = -4,
    APC_ERR_EXP_OVERFLOW = -5
} ApcStatus;

/* Chunk integer type */
typedef int data_t;

/*
 * Doubly linked list node storing a base-10000 chunk.
 * head -> most significant chunk
 * tail -> least significant chunk
 */
typedef struct node {
    struct node *prev;
    data_t num;
    struct node *next;
} Dlist;

/*
 * Arbitrary-precision signed decimal number:
 *   value = sign * (integer(head..tail) / 10^scale)
 *
 * Invariants for a normalized BigNum:
 *   - len >= 1, head != NULL, tail != NULL
 *   - Every node satisfies 0 <= num < APC_BASE
 *   - head->num != 0 unless the number is zero (len == 1 && head->num == 0)
 *   - Zero always has sign == +1 and scale == 0
 */
typedef struct {
    Dlist *head;
    Dlist *tail;
    size_t len;
    int sign;     /* +1 for >= 0, -1 for < 0 */
    size_t scale; /* Number of fractional decimal digits */
} BigNum;

/* ============================================================================
 * Lifecycle, Conversion & Utility Functions (src/bignum.c)
 * ============================================================================ */

void bignum_init(BigNum *n);
void bignum_free(BigNum *n);
ApcStatus bignum_copy(const BigNum *src, BigNum *dst);
ApcStatus bignum_from_uint64(uint64_t val, BigNum *out);
ApcStatus bignum_from_string(const char *str, BigNum *out);

/* Caller owns returned heap string and must free() it. Returns NULL on OOM. */
char *bignum_to_string(const BigNum *n);

void bignum_normalize(BigNum *n);
void bignum_trim_trailing_zeros(BigNum *n);
bool bignum_is_zero(const BigNum *n);

/* Magnitude-only comparison: returns -1, 0, or +1 */
int bignum_compare_mag(const BigNum *a, const BigNum *b);

/* Full signed comparison (respects sign and scale): returns -1, 0, or +1 */
int bignum_compare(const BigNum *a, const BigNum *b);

/* Debug dump of underlying doubly linked list structure */
void bignum_print_debug(const BigNum *n, FILE *out);

/* Human-readable error description */
const char *apc_strerror(ApcStatus status);

/* ============================================================================
 * Internal Low-Level List Helpers (src/bignum.c)
 * ============================================================================ */

ApcStatus dlist_push_front(BigNum *n, data_t val);
ApcStatus dlist_push_back(BigNum *n, data_t val);
void dlist_pop_front(BigNum *n);
void dlist_pop_back(BigNum *n);
void dlist_strip_leading_zeros(BigNum *n);

/* Unsigned magnitude operations on raw Dlist chunks (ignoring sign/scale) */
int dlist_compare_raw(const BigNum *a, const BigNum *b);
ApcStatus dlist_add_raw(const BigNum *a, const BigNum *b, BigNum *out);
ApcStatus dlist_sub_raw(const BigNum *a, const BigNum *b, BigNum *out); /* requires |a| >= |b| */
ApcStatus dlist_mul_small(const BigNum *a, data_t m, BigNum *out);
ApcStatus dlist_div_small(BigNum *a, data_t d, data_t *rem_out);
ApcStatus dlist_shift_dec_left(BigNum *n, size_t digits);

/* Align copies of a and b to common scale = max(a->scale, b->scale) */
ApcStatus bignum_align_scales(const BigNum *a, const BigNum *b,
                              BigNum *a_out, BigNum *b_out, size_t *common_scale);

/* ============================================================================
 * Arithmetic Operations
 * ============================================================================ */

/* Addition: result = a + b (src/addition.c) */
ApcStatus apc_add(const BigNum *a, const BigNum *b, BigNum *result);

/* Subtraction: result = a - b (src/subtraction.c) */
ApcStatus apc_sub(const BigNum *a, const BigNum *b, BigNum *result);

/* Multiplication: result = a * b (src/multiplication.c) */
ApcStatus apc_mul(const BigNum *a, const BigNum *b, BigNum *result);

/*
 * Unsigned integer division with remainder on raw Dlist magnitudes:
 *   u = q * v + r,  0 <= r < v
 * q_out and/or r_out may be NULL if not needed. (src/division.c)
 */
ApcStatus dlist_divmod_raw(const BigNum *u, const BigNum *v,
                           BigNum *q_out, BigNum *r_out);

/* Division: result = a / b truncated to div_scale decimal places (src/division.c) */
ApcStatus apc_div(const BigNum *a, const BigNum *b, size_t div_scale, BigNum *result);

/* Integer division: result = trunc(a / b) (src/division.c) */
ApcStatus apc_int_div(const BigNum *a, const BigNum *b, BigNum *result);

/* Modulus: result = a % b satisfying a = trunc(a / b) * b + (a % b) (src/modulus.c) */
ApcStatus apc_mod(const BigNum *a, const BigNum *b, BigNum *result);

/* Power: result = base ^ exp (integer exponents; negative uses div_scale) (src/power.c) */
ApcStatus apc_pow(const BigNum *base, const BigNum *exp, size_t div_scale, BigNum *result);

#endif /* APC_H */
