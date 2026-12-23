#include "apc.h"

/*
 * ============================================================================
 * Addition: result = a + b
 * ============================================================================
 * Supports arbitrarily large signed integers and decimal numbers.
 * Aligns decimal scales, then dispatches to magnitude addition or subtraction
 * according to operand signs.
 */
ApcStatus apc_add(const BigNum *a, const BigNum *b, BigNum *result)
{
    if (!a || !b || !result) {
        return APC_ERR_INVALID_INPUT;
    }

    /* Fast paths when either operand is zero */
    if (bignum_is_zero(a)) {
        ApcStatus st = bignum_copy(b, result);
        if (st == APC_OK) {
            bignum_trim_trailing_zeros(result);
        }
        return st;
    }
    if (bignum_is_zero(b)) {
        ApcStatus st = bignum_copy(a, result);
        if (st == APC_OK) {
            bignum_trim_trailing_zeros(result);
        }
        return st;
    }

    BigNum a_al, b_al, tmp;
    size_t common_scale = 0;
    bignum_init(&tmp);

    ApcStatus st = bignum_align_scales(a, b, &a_al, &b_al, &common_scale);
    if (st != APC_OK) {
        return st;
    }

    if (a->sign == b->sign) {
        st = dlist_add_raw(&a_al, &b_al, &tmp);
        if (st == APC_OK) {
            tmp.sign = a->sign;
            tmp.scale = common_scale;
        }
    } else {
        int cmp = dlist_compare_raw(&a_al, &b_al);
        if (cmp == 0) {
            st = bignum_from_uint64(0, &tmp);
        } else if (cmp > 0) {
            st = dlist_sub_raw(&a_al, &b_al, &tmp);
            if (st == APC_OK) {
                tmp.sign = a->sign;
                tmp.scale = common_scale;
            }
        } else {
            st = dlist_sub_raw(&b_al, &a_al, &tmp);
            if (st == APC_OK) {
                tmp.sign = b->sign;
                tmp.scale = common_scale;
            }
        }
    }

    bignum_free(&a_al);
    bignum_free(&b_al);

    if (st != APC_OK) {
        bignum_free(&tmp);
        return st;
    }

    bignum_trim_trailing_zeros(&tmp);
    bignum_free(result);
    *result = tmp;
    return APC_OK;
}
