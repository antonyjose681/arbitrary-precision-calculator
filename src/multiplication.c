#include "apc.h"

#include <stdlib.h>

/*
 * ============================================================================
 * Multiplication: result = a * b
 * ============================================================================
 * Uses schoolbook base-10000 multiplication with 64-bit accumulation and
 * per-row carry propagation so intermediate values can never overflow.
 */
ApcStatus apc_mul(const BigNum *a, const BigNum *b, BigNum *result)
{
    if (!a || !b || !result) {
        return APC_ERR_INVALID_INPUT;
    }

    if (bignum_is_zero(a) || bignum_is_zero(b)) {
        return bignum_from_uint64(0, result);
    }

    size_t len1 = a->len;
    size_t len2 = b->len;
    size_t res_size = len1 + len2;

    uint64_t *acc = (uint64_t *)calloc(res_size, sizeof(uint64_t));
    if (!acc) {
        return APC_ERR_MEMORY;
    }

    /* Multiply from least significant chunk (tail) to most significant (head) */
    size_t i = 0;
    for (const Dlist *pa = a->tail; pa != NULL; pa = pa->prev, i++) {
        uint64_t carry = 0;
        uint64_t av = (uint64_t)pa->num;
        size_t j = 0;

        for (const Dlist *pb = b->tail; pb != NULL; pb = pb->prev, j++) {
            uint64_t cur = acc[i + j] + av * (uint64_t)pb->num + carry;
            acc[i + j] = cur % APC_BASE;
            carry = cur / APC_BASE;
        }

        size_t pos = i + j;
        while (carry > 0) {
            uint64_t cur = acc[pos] + carry;
            acc[pos] = cur % APC_BASE;
            carry = cur / APC_BASE;
            pos++;
        }
    }

    /* Find highest non-zero chunk to avoid creating redundant leading zeros */
    size_t top = res_size;
    while (top > 1 && acc[top - 1] == 0) {
        top--;
    }

    /* Build result doubly linked list (keeping ALL intermediate zero chunks!) */
    BigNum tmp;
    bignum_init(&tmp);
    for (size_t k = 0; k < top; k++) {
        ApcStatus st = dlist_push_front(&tmp, (data_t)acc[k]);
        if (st != APC_OK) {
            free(acc);
            bignum_free(&tmp);
            return st;
        }
    }
    free(acc);

    tmp.sign = a->sign * b->sign;
    tmp.scale = a->scale + b->scale;
    bignum_trim_trailing_zeros(&tmp);

    bignum_free(result);
    *result = tmp;
    return APC_OK;
}
