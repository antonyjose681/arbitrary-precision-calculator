#include "apc.h"

#include <limits.h>

/*
 * ============================================================================
 * Exponentiation: result = base ^ exp
 * ============================================================================
 * Uses binary exponentiation (exponentiation by squaring).
 * Supports integer exponents (positive, zero, and negative) and arbitrary
 * integer or decimal bases.
 */

static bool bignum_to_uint64_mag(const BigNum *n, uint64_t *out)
{
    uint64_t val = 0;
    for (const Dlist *cur = n->head; cur != NULL; cur = cur->next) {
        if (val > (UINT64_MAX - (uint64_t)cur->num) / APC_BASE) {
            return false;
        }
        val = val * APC_BASE + (uint64_t)cur->num;
    }
    *out = val;
    return true;
}

static size_t bignum_approx_digits(const BigNum *n)
{
    if (!n || n->len == 0 || !n->head) {
        return 1;
    }
    size_t digits = (n->len - 1) * APC_BASE_DIGITS;
    data_t top = n->head->num;
    do {
        digits++;
        top /= 10;
    } while (top > 0);
    return digits;
}

ApcStatus apc_pow(const BigNum *base, const BigNum *exp, size_t div_scale, BigNum *result)
{
    if (!base || !exp || !result) {
        return APC_ERR_INVALID_INPUT;
    }

    /* Copy and trim exponent so values like 3.00 are treated as integer 3 */
    BigNum exp_clean;
    bignum_init(&exp_clean);
    ApcStatus st = bignum_copy(exp, &exp_clean);
    if (st != APC_OK) {
        return st;
    }
    bignum_trim_trailing_zeros(&exp_clean);

    if (exp_clean.scale > 0) {
        bignum_free(&exp_clean);
        return APC_ERR_NON_INT_EXP;
    }

    /* x ^ 0 = 1 */
    if (bignum_is_zero(&exp_clean)) {
        bignum_free(&exp_clean);
        return bignum_from_uint64(1, result);
    }

    /* 0 ^ e */
    if (bignum_is_zero(base)) {
        int exp_sign = exp_clean.sign;
        bignum_free(&exp_clean);
        if (exp_sign < 0) {
            return APC_ERR_DIV_BY_ZERO;
        }
        return bignum_from_uint64(0, result);
    }

    /* (+1) ^ e = 1, (-1) ^ e = +/-1 (handles arbitrarily large exponents) */
    if (base->scale == 0 && base->len == 1 && base->head->num == 1) {
        int parity = exp_clean.tail->num % 2;
        int base_sign = base->sign;
        bignum_free(&exp_clean);

        BigNum one;
        bignum_init(&one);
        st = bignum_from_uint64(1, &one);
        if (st != APC_OK) {
            return st;
        }
        if (base_sign < 0 && parity != 0) {
            one.sign = -1;
        }
        bignum_free(result);
        *result = one;
        return APC_OK;
    }

    uint64_t e = 0;
    if (!bignum_to_uint64_mag(&exp_clean, &e)) {
        bignum_free(&exp_clean);
        return APC_ERR_EXP_OVERFLOW;
    }
    int exp_sign = exp_clean.sign;
    bignum_free(&exp_clean);

    /* Guard against astronomical outputs exhausting memory */
    size_t base_digits = bignum_approx_digits(base);
    size_t max_growth = (base_digits > base->scale) ? base_digits : base->scale;
    if (max_growth < 1) {
        max_growth = 1;
    }
    if (e > APC_MAX_POW_DIGITS || (e > APC_MAX_POW_DIGITS / (uint64_t)max_growth)) {
        /* Allow small bases like 2^100000 (log10(2) ~ 0.301): check tighter for single-digit bases */
        if (!(base->scale == 0 && base->len == 1 && base->head->num < 10 &&
              e <= APC_MAX_POW_DIGITS * 3ULL)) {
            return APC_ERR_EXP_OVERFLOW;
        }
    }

    /* Binary exponentiation */
    BigNum acc, cur_base;
    bignum_init(&acc);
    bignum_init(&cur_base);

    st = bignum_from_uint64(1, &acc);
    if (st != APC_OK) {
        return st;
    }
    st = bignum_copy(base, &cur_base);
    if (st != APC_OK) {
        bignum_free(&acc);
        return st;
    }

    uint64_t rem_exp = e;
    while (rem_exp > 0) {
        if (rem_exp & 1ULL) {
            st = apc_mul(&acc, &cur_base, &acc);
            if (st != APC_OK) {
                bignum_free(&acc);
                bignum_free(&cur_base);
                return st;
            }
        }
        rem_exp >>= 1;
        if (rem_exp > 0) {
            st = apc_mul(&cur_base, &cur_base, &cur_base);
            if (st != APC_OK) {
                bignum_free(&acc);
                bignum_free(&cur_base);
                return st;
            }
        }
    }
    bignum_free(&cur_base);

    if (exp_sign < 0) {
        BigNum one;
        bignum_init(&one);
        st = bignum_from_uint64(1, &one);
        if (st == APC_OK) {
            st = apc_div(&one, &acc, div_scale, result);
        }
        bignum_free(&one);
        bignum_free(&acc);
        return st;
    }

    bignum_trim_trailing_zeros(&acc);
    bignum_free(result);
    *result = acc;
    return APC_OK;
}
