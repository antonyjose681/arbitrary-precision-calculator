#include "apc.h"

/*
 * ============================================================================
 * Modulus: result = a % b
 * ============================================================================
 * Satisfies: a = trunc(a / b) * b + (a % b)
 * Supports both integers and decimal numbers of arbitrary precision.
 */
ApcStatus apc_mod(const BigNum *a, const BigNum *b, BigNum *result)
{
    if (!a || !b || !result) {
        return APC_ERR_INVALID_INPUT;
    }
    if (bignum_is_zero(b)) {
        return APC_ERR_DIV_BY_ZERO;
    }
    if (bignum_is_zero(a)) {
        return bignum_from_uint64(0, result);
    }

    BigNum a_al, b_al, rem;
    size_t common_scale = 0;
    bignum_init(&rem);

    ApcStatus st = bignum_align_scales(a, b, &a_al, &b_al, &common_scale);
    if (st != APC_OK) {
        return st;
    }

    st = dlist_divmod_raw(&a_al, &b_al, NULL, &rem);
    bignum_free(&a_al);
    bignum_free(&b_al);
    if (st != APC_OK) {
        bignum_free(&rem);
        return st;
    }

    if (bignum_is_zero(&rem)) {
        rem.sign = 1;
        rem.scale = 0;
    } else {
        rem.sign = a->sign;
        rem.scale = common_scale;
        bignum_trim_trailing_zeros(&rem);
    }

    bignum_free(result);
    *result = rem;
    return APC_OK;
}
