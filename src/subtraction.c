#include "apc.h"

/*
 * ============================================================================
 * Subtraction: result = a - b
 * ============================================================================
 * Implemented cleanly via a + (-b) without mutating inputs.
 */
ApcStatus apc_sub(const BigNum *a, const BigNum *b, BigNum *result)
{
    if (!a || !b || !result) {
        return APC_ERR_INVALID_INPUT;
    }

    if (bignum_is_zero(b)) {
        ApcStatus st = bignum_copy(a, result);
        if (st == APC_OK) {
            bignum_trim_trailing_zeros(result);
        }
        return st;
    }

    /* Shallow view of b with negated sign (head/tail are read-only in apc_add) */
    BigNum neg_b = *b;
    neg_b.sign = -b->sign;

    return apc_add(a, &neg_b, result);
}
