#include "apc.h"

/*
 * ============================================================================
 * Division: dlist_divmod_raw, apc_div, apc_int_div
 * ============================================================================
 * True arbitrary-precision long division in base 10000:
 *   - Fast O(n) single-chunk path when divisor fits in one chunk (< 10000)
 *   - Tight 2-chunk quotient estimation + bounded binary search for arbitrary
 *     multi-chunk divisors (1-2 trials per output chunk, zero overflow risk)
 */

ApcStatus dlist_divmod_raw(const BigNum *u, const BigNum *v,
                           BigNum *q_out, BigNum *r_out)
{
    if (!u || !v) {
        return APC_ERR_INVALID_INPUT;
    }
    if (bignum_is_zero(v)) {
        return APC_ERR_DIV_BY_ZERO;
    }

    int cmp = dlist_compare_raw(u, v);
    if (cmp < 0) {
        BigNum q_zero, r_copy;
        bignum_init(&q_zero);
        bignum_init(&r_copy);

        if (q_out) {
            ApcStatus st = bignum_from_uint64(0, &q_zero);
            if (st != APC_OK) {
                return st;
            }
        }
        if (r_out) {
            ApcStatus st = bignum_copy(u, &r_copy);
            if (st != APC_OK) {
                bignum_free(&q_zero);
                return st;
            }
            r_copy.sign = 1;
            r_copy.scale = 0;
            bignum_normalize(&r_copy);
        }
        if (q_out) {
            bignum_free(q_out);
            *q_out = q_zero;
        }
        if (r_out) {
            bignum_free(r_out);
            *r_out = r_copy;
        }
        return APC_OK;
    }

    if (cmp == 0) {
        BigNum q_one, r_zero;
        bignum_init(&q_one);
        bignum_init(&r_zero);

        if (q_out) {
            ApcStatus st = bignum_from_uint64(1, &q_one);
            if (st != APC_OK) {
                return st;
            }
        }
        if (r_out) {
            ApcStatus st = bignum_from_uint64(0, &r_zero);
            if (st != APC_OK) {
                bignum_free(&q_one);
                return st;
            }
        }
        if (q_out) {
            bignum_free(q_out);
            *q_out = q_one;
        }
        if (r_out) {
            bignum_free(r_out);
            *r_out = r_zero;
        }
        return APC_OK;
    }

    /* Fast path: single-chunk divisor (1 <= d <= 9999) */
    if (v->len == 1) {
        uint64_t d = (uint64_t)v->head->num;
        uint64_t rem = 0;
        BigNum q;
        bignum_init(&q);

        for (const Dlist *cur = u->head; cur != NULL; cur = cur->next) {
            rem = rem * APC_BASE + (uint64_t)cur->num;
            data_t qd = (data_t)(rem / d);
            rem %= d;
            if (q_out) {
                ApcStatus st = dlist_push_back(&q, qd);
                if (st != APC_OK) {
                    bignum_free(&q);
                    return st;
                }
            }
        }

        BigNum r;
        bignum_init(&r);
        if (r_out) {
            ApcStatus st = bignum_from_uint64(rem, &r);
            if (st != APC_OK) {
                bignum_free(&q);
                return st;
            }
        }
        if (q_out) {
            bignum_normalize(&q);
            bignum_free(q_out);
            *q_out = q;
        }
        if (r_out) {
            bignum_free(r_out);
            *r_out = r;
        }
        return APC_OK;
    }

    /* General path: multi-chunk divisor (v->len >= 2) */
    uint64_t v_hi = (uint64_t)v->head->num * APC_BASE + (uint64_t)v->head->next->num;

    BigNum rem, q, prod, next_rem;
    bignum_init(&rem);
    bignum_init(&q);
    bignum_init(&prod);
    bignum_init(&next_rem);

    ApcStatus st = bignum_from_uint64(0, &rem);
    if (st != APC_OK) {
        return st;
    }

    for (const Dlist *cur = u->head; cur != NULL; cur = cur->next) {
        /* Shift rem left by one base-10000 chunk and bring down cur->num */
        if (rem.len == 1 && rem.head->num == 0) {
            rem.head->num = cur->num;
        } else {
            st = dlist_push_back(&rem, cur->num);
            if (st != APC_OK) {
                goto cleanup_err;
            }
        }

        data_t q_digit = 0;
        int rcmp = dlist_compare_raw(&rem, v);

        if (rcmp == 0) {
            q_digit = 1;
            st = bignum_from_uint64(0, &rem);
            if (st != APC_OK) {
                goto cleanup_err;
            }
        } else if (rcmp > 0) {
            /* Compute tight mathematically valid bounds [lo, hi] for q_digit */
            uint64_t rem_hi;
            if (rem.len == v->len) {
                rem_hi = (uint64_t)rem.head->num * APC_BASE +
                         (uint64_t)rem.head->next->num;
            } else {
                /* rem.len == v->len + 1 (>= 3) */
                rem_hi = ((uint64_t)rem.head->num * APC_BASE +
                          (uint64_t)rem.head->next->num) * APC_BASE +
                         (uint64_t)rem.head->next->next->num;
            }

            uint64_t lo_u = rem_hi / (v_hi + 1ULL);
            uint64_t hi_u = (rem_hi + 1ULL) / v_hi;
            if (lo_u < 1ULL) {
                lo_u = 1ULL;
            }
            if (hi_u > (uint64_t)(APC_BASE - 1)) {
                hi_u = (uint64_t)(APC_BASE - 1);
            }
            if (lo_u > hi_u) {
                lo_u = 1ULL;
                hi_u = (uint64_t)(APC_BASE - 1);
            }

            data_t lo = (data_t)lo_u;
            data_t hi = (data_t)hi_u;
            data_t best = lo;

            while (lo <= hi) {
                data_t mid = lo + (hi - lo) / 2;
                st = dlist_mul_small(v, mid, &prod);
                if (st != APC_OK) {
                    goto cleanup_err;
                }
                int pcmp = dlist_compare_raw(&prod, &rem);
                if (pcmp <= 0) {
                    best = mid;
                    lo = mid + 1;
                } else {
                    hi = mid - 1;
                }
            }

            q_digit = best;
            st = dlist_mul_small(v, q_digit, &prod);
            if (st != APC_OK) {
                goto cleanup_err;
            }
            st = dlist_sub_raw(&rem, &prod, &next_rem);
            if (st != APC_OK) {
                goto cleanup_err;
            }
            bignum_free(&rem);
            rem = next_rem;
            bignum_init(&next_rem);
        }

        if (q_out) {
            st = dlist_push_back(&q, q_digit);
            if (st != APC_OK) {
                goto cleanup_err;
            }
        }
    }

    bignum_free(&prod);
    bignum_free(&next_rem);

    if (q_out) {
        bignum_normalize(&q);
        bignum_free(q_out);
        *q_out = q;
    } else {
        bignum_free(&q);
    }

    if (r_out) {
        bignum_normalize(&rem);
        bignum_free(r_out);
        *r_out = rem;
    } else {
        bignum_free(&rem);
    }
    return APC_OK;

cleanup_err:
    bignum_free(&rem);
    bignum_free(&q);
    bignum_free(&prod);
    bignum_free(&next_rem);
    return st;
}

ApcStatus apc_div(const BigNum *a, const BigNum *b, size_t div_scale, BigNum *result)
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

    /*
     * Compute floor((|a| / |b|) * 10^div_scale) / 10^div_scale:
     *   (|a| / |b|) * 10^S = (A * 10^(S + sb)) / (B * 10^sa)
     */
    BigNum num, den, quot;
    bignum_init(&num);
    bignum_init(&den);
    bignum_init(&quot);

    ApcStatus st = bignum_copy(a, &num);
    if (st != APC_OK) {
        return st;
    }
    st = bignum_copy(b, &den);
    if (st != APC_OK) {
        bignum_free(&num);
        return st;
    }
    num.sign = 1;
    num.scale = 0;
    den.sign = 1;
    den.scale = 0;

    if (div_scale + b->scale >= a->scale) {
        size_t shift = (div_scale + b->scale) - a->scale;
        st = dlist_shift_dec_left(&num, shift);
    } else {
        size_t shift = a->scale - (div_scale + b->scale);
        st = dlist_shift_dec_left(&den, shift);
    }
    if (st != APC_OK) {
        bignum_free(&num);
        bignum_free(&den);
        return st;
    }

    st = dlist_divmod_raw(&num, &den, &quot, NULL);
    bignum_free(&num);
    bignum_free(&den);
    if (st != APC_OK) {
        bignum_free(&quot);
        return st;
    }

    if (bignum_is_zero(&quot)) {
        quot.sign = 1;
        quot.scale = 0;
    } else {
        quot.sign = a->sign * b->sign;
        quot.scale = div_scale;
        bignum_trim_trailing_zeros(&quot);
    }

    bignum_free(result);
    *result = quot;
    return APC_OK;
}

ApcStatus apc_int_div(const BigNum *a, const BigNum *b, BigNum *result)
{
    return apc_div(a, b, 0, result);
}
