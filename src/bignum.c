#include "apc.h"

#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(INT_MAX >= 2147483647, "APC requires int to be at least 32 bits");

void bignum_init(BigNum *n)
{
    if (!n) {
        return;
    }
    n->head = NULL;
    n->tail = NULL;
    n->len = 0;
    n->sign = 1;
    n->scale = 0;
}

void bignum_free(BigNum *n)
{
    if (!n) {
        return;
    }
    Dlist *cur = n->head;
    while (cur != NULL) {
        Dlist *next = cur->next;
        free(cur);
        cur = next;
    }
    n->head = NULL;
    n->tail = NULL;
    n->len = 0;
    n->sign = 1;
    n->scale = 0;
}

ApcStatus dlist_push_front(BigNum *n, data_t val)
{
    Dlist *node = (Dlist *)malloc(sizeof(Dlist));
    if (!node) {
        return APC_ERR_MEMORY;
    }
    node->num = val;
    node->prev = NULL;
    node->next = n->head;

    if (n->head != NULL) {
        n->head->prev = node;
    } else {
        n->tail = node;
    }
    n->head = node;
    n->len++;
    return APC_OK;
}

ApcStatus dlist_push_back(BigNum *n, data_t val)
{
    Dlist *node = (Dlist *)malloc(sizeof(Dlist));
    if (!node) {
        return APC_ERR_MEMORY;
    }
    node->num = val;
    node->prev = n->tail;
    node->next = NULL;

    if (n->tail != NULL) {
        n->tail->next = node;
    } else {
        n->head = node;
    }
    n->tail = node;
    n->len++;
    return APC_OK;
}

void dlist_pop_front(BigNum *n)
{
    if (!n || !n->head) {
        return;
    }
    Dlist *old = n->head;
    n->head = old->next;
    if (n->head != NULL) {
        n->head->prev = NULL;
    } else {
        n->tail = NULL;
    }
    free(old);
    n->len--;
}

void dlist_pop_back(BigNum *n)
{
    if (!n || !n->tail) {
        return;
    }
    Dlist *old = n->tail;
    n->tail = old->prev;
    if (n->tail != NULL) {
        n->tail->next = NULL;
    } else {
        n->head = NULL;
    }
    free(old);
    n->len--;
}

void dlist_strip_leading_zeros(BigNum *n)
{
    if (!n) {
        return;
    }
    while (n->len > 1 && n->head != NULL && n->head->num == 0) {
        dlist_pop_front(n);
    }
}

void bignum_normalize(BigNum *n)
{
    if (!n) {
        return;
    }
    if (n->len == 0) {
        /* Fallback to zero if somehow empty */
        if (dlist_push_back(n, 0) == APC_OK) {
            n->sign = 1;
            n->scale = 0;
        }
        return;
    }
    dlist_strip_leading_zeros(n);
    if (n->len == 1 && n->head->num == 0) {
        n->sign = 1;
        n->scale = 0;
    }
}

bool bignum_is_zero(const BigNum *n)
{
    if (!n || !n->head) {
        return true;
    }
    const Dlist *cur = n->head;
    while (cur != NULL) {
        if (cur->num != 0) {
            return false;
        }
        cur = cur->next;
    }
    return true;
}

ApcStatus dlist_div_small(BigNum *a, data_t d, data_t *rem_out)
{
    if (!a || d <= 0) {
        return APC_ERR_DIV_BY_ZERO;
    }
    uint64_t rem = 0;
    for (Dlist *cur = a->head; cur != NULL; cur = cur->next) {
        rem = rem * APC_BASE + (uint64_t)cur->num;
        cur->num = (data_t)(rem / (uint64_t)d);
        rem %= (uint64_t)d;
    }
    dlist_strip_leading_zeros(a);
    if (rem_out) {
        *rem_out = (data_t)rem;
    }
    return APC_OK;
}

void bignum_trim_trailing_zeros(BigNum *n)
{
    if (!n || n->len == 0) {
        return;
    }
    bignum_normalize(n);
    if (n->scale == 0 || bignum_is_zero(n)) {
        return;
    }

    /* Fast path: drop full trailing zero chunks (4 decimal zeros each) */
    while (n->scale >= APC_BASE_DIGITS && n->len > 1 && n->tail->num == 0) {
        dlist_pop_back(n);
        n->scale -= APC_BASE_DIGITS;
    }

    /* Drop remaining individual trailing decimal zeros */
    while (n->scale > 0 && n->tail != NULL && (n->tail->num % 10) == 0) {
        dlist_div_small(n, 10, NULL);
        n->scale--;
        if (bignum_is_zero(n)) {
            n->sign = 1;
            n->scale = 0;
            return;
        }
    }
}

ApcStatus bignum_copy(const BigNum *src, BigNum *dst)
{
    if (!src || !dst) {
        return APC_ERR_INVALID_INPUT;
    }
    if (src == dst) {
        return APC_OK;
    }

    BigNum tmp;
    bignum_init(&tmp);
    tmp.sign = src->sign;
    tmp.scale = src->scale;

    for (const Dlist *cur = src->head; cur != NULL; cur = cur->next) {
        ApcStatus st = dlist_push_back(&tmp, cur->num);
        if (st != APC_OK) {
            bignum_free(&tmp);
            return st;
        }
    }
    if (tmp.len == 0) {
        ApcStatus st = dlist_push_back(&tmp, 0);
        if (st != APC_OK) {
            bignum_free(&tmp);
            return st;
        }
    }

    bignum_free(dst);
    *dst = tmp;
    return APC_OK;
}

ApcStatus bignum_from_uint64(uint64_t val, BigNum *out)
{
    if (!out) {
        return APC_ERR_INVALID_INPUT;
    }
    BigNum tmp;
    bignum_init(&tmp);

    if (val == 0) {
        ApcStatus st = dlist_push_back(&tmp, 0);
        if (st != APC_OK) {
            bignum_free(&tmp);
            return st;
        }
    } else {
        while (val > 0) {
            data_t chunk = (data_t)(val % APC_BASE);
            ApcStatus st = dlist_push_front(&tmp, chunk);
            if (st != APC_OK) {
                bignum_free(&tmp);
                return st;
            }
            val /= APC_BASE;
        }
    }

    bignum_free(out);
    *out = tmp;
    return APC_OK;
}

ApcStatus bignum_from_string(const char *str, BigNum *out)
{
    if (!str || !out) {
        return APC_ERR_INVALID_INPUT;
    }

    /* Trim leading whitespace */
    const char *p = str;
    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    if (*p == '\0') {
        return APC_ERR_INVALID_INPUT;
    }

    /* Optional sign */
    int sign = 1;
    if (*p == '+') {
        p++;
    } else if (*p == '-') {
        sign = -1;
        p++;
    }

    /* Find end of numeric token (before trailing whitespace) */
    const char *start = p;
    const char *dot = NULL;
    size_t digit_count = 0;

    while (*p != '\0' && !isspace((unsigned char)*p)) {
        if (*p == '.') {
            if (dot != NULL) {
                return APC_ERR_INVALID_INPUT; /* Multiple decimal points */
            }
            dot = p;
        } else if (isdigit((unsigned char)*p)) {
            digit_count++;
        } else {
            return APC_ERR_INVALID_INPUT; /* Invalid character */
        }
        p++;
    }
    const char *end = p;

    /* Ensure only trailing whitespace remains */
    while (*p != '\0') {
        if (!isspace((unsigned char)*p)) {
            return APC_ERR_INVALID_INPUT;
        }
        p++;
    }

    if (digit_count == 0) {
        return APC_ERR_INVALID_INPUT;
    }

    size_t scale = (dot != NULL) ? (size_t)(end - dot - 1) : 0;

    BigNum tmp;
    bignum_init(&tmp);
    tmp.sign = sign;
    tmp.scale = scale;

    /* Slice digits from right to left in base-10000 chunks, skipping '.' */
    const char *q = end;
    while (q > start) {
        data_t chunk = 0;
        data_t mult = 1;
        int taken = 0;

        while (q > start && taken < APC_BASE_DIGITS) {
            q--;
            if (*q == '.') {
                continue;
            }
            chunk += (data_t)(*q - '0') * mult;
            mult *= 10;
            taken++;
        }
        if (taken > 0) {
            ApcStatus st = dlist_push_front(&tmp, chunk);
            if (st != APC_OK) {
                bignum_free(&tmp);
                return st;
            }
        }
    }

    bignum_trim_trailing_zeros(&tmp);
    bignum_free(out);
    *out = tmp;
    return APC_OK;
}

char *bignum_to_string(const BigNum *n)
{
    if (!n || n->len == 0 || !n->head) {
        char *z = (char *)malloc(2);
        if (z) {
            z[0] = '0';
            z[1] = '\0';
        }
        return z;
    }

    if (bignum_is_zero(n)) {
        char *z = (char *)malloc(2);
        if (z) {
            z[0] = '0';
            z[1] = '\0';
        }
        return z;
    }

    /* Step 1: Format raw magnitude digits into a temporary buffer */
    size_t raw_cap = n->len * APC_BASE_DIGITS + 1;
    char *raw = (char *)malloc(raw_cap);
    if (!raw) {
        return NULL;
    }

    char *w = raw;
    const Dlist *cur = n->head;
    w += sprintf(w, "%d", cur->num);
    cur = cur->next;
    while (cur != NULL) {
        w += sprintf(w, "%04d", cur->num);
        cur = cur->next;
    }
    size_t raw_len = (size_t)(w - raw);

    /* Step 2: Assemble final string with sign and optional decimal point */
    size_t sign_len = (n->sign < 0) ? 1 : 0;
    size_t out_len;
    if (n->scale == 0) {
        out_len = sign_len + raw_len;
    } else if (n->scale >= raw_len) {
        /* Format: [-]0.<leading_zeros><raw> */
        out_len = sign_len + 2 + (n->scale - raw_len) + raw_len;
    } else {
        /* Format: [-]<int_part>.<frac_part> */
        out_len = sign_len + raw_len + 1;
    }

    char *out = (char *)malloc(out_len + 1);
    if (!out) {
        free(raw);
        return NULL;
    }

    char *p = out;
    if (n->sign < 0) {
        *p++ = '-';
    }

    if (n->scale == 0) {
        memcpy(p, raw, raw_len);
        p += raw_len;
    } else if (n->scale >= raw_len) {
        size_t pad_zeros = n->scale - raw_len;
        *p++ = '0';
        *p++ = '.';
        if (pad_zeros > 0) {
            memset(p, '0', pad_zeros);
            p += pad_zeros;
        }
        memcpy(p, raw, raw_len);
        p += raw_len;
    } else {
        size_t int_len = raw_len - n->scale;
        memcpy(p, raw, int_len);
        p += int_len;
        *p++ = '.';
        memcpy(p, raw + int_len, n->scale);
        p += n->scale;
    }

    *p = '\0';
    free(raw);
    return out;
}

int dlist_compare_raw(const BigNum *a, const BigNum *b)
{
    if (a->len != b->len) {
        return (a->len > b->len) ? 1 : -1;
    }
    const Dlist *pa = a->head;
    const Dlist *pb = b->head;
    while (pa != NULL && pb != NULL) {
        if (pa->num != pb->num) {
            return (pa->num > pb->num) ? 1 : -1;
        }
        pa = pa->next;
        pb = pb->next;
    }
    return 0;
}

ApcStatus dlist_add_raw(const BigNum *a, const BigNum *b, BigNum *out)
{
    BigNum tmp;
    bignum_init(&tmp);

    const Dlist *pa = a->tail;
    const Dlist *pb = b->tail;
    data_t carry = 0;

    while (pa != NULL || pb != NULL || carry > 0) {
        data_t sum = carry;
        if (pa != NULL) {
            sum += pa->num;
            pa = pa->prev;
        }
        if (pb != NULL) {
            sum += pb->num;
            pb = pb->prev;
        }
        if (sum >= APC_BASE) {
            carry = 1;
            sum -= APC_BASE;
        } else {
            carry = 0;
        }
        ApcStatus st = dlist_push_front(&tmp, sum);
        if (st != APC_OK) {
            bignum_free(&tmp);
            return st;
        }
    }

    bignum_normalize(&tmp);
    bignum_free(out);
    *out = tmp;
    return APC_OK;
}

ApcStatus dlist_sub_raw(const BigNum *a, const BigNum *b, BigNum *out)
{
    /* Precondition: magnitude(a) >= magnitude(b) */
    BigNum tmp;
    bignum_init(&tmp);

    const Dlist *pa = a->tail;
    const Dlist *pb = b->tail;
    data_t borrow = 0;

    while (pa != NULL || pb != NULL) {
        data_t da = pa ? pa->num : 0;
        data_t db = pb ? pb->num : 0;
        data_t diff = da - db - borrow;

        if (diff < 0) {
            diff += APC_BASE;
            borrow = 1;
        } else {
            borrow = 0;
        }

        ApcStatus st = dlist_push_front(&tmp, diff);
        if (st != APC_OK) {
            bignum_free(&tmp);
            return st;
        }
        if (pa) {
            pa = pa->prev;
        }
        if (pb) {
            pb = pb->prev;
        }
    }

    bignum_normalize(&tmp);
    bignum_free(out);
    *out = tmp;
    return APC_OK;
}

ApcStatus dlist_mul_small(const BigNum *a, data_t m, BigNum *out)
{
    if (m == 0 || bignum_is_zero(a)) {
        return bignum_from_uint64(0, out);
    }
    if (m == 1) {
        ApcStatus st = bignum_copy(a, out);
        if (st == APC_OK) {
            out->sign = 1;
            out->scale = 0;
        }
        return st;
    }

    BigNum tmp;
    bignum_init(&tmp);

    uint64_t carry = 0;
    for (const Dlist *cur = a->tail; cur != NULL; cur = cur->prev) {
        uint64_t prod = (uint64_t)cur->num * (uint64_t)m + carry;
        ApcStatus st = dlist_push_front(&tmp, (data_t)(prod % APC_BASE));
        if (st != APC_OK) {
            bignum_free(&tmp);
            return st;
        }
        carry = prod / APC_BASE;
    }
    while (carry > 0) {
        ApcStatus st = dlist_push_front(&tmp, (data_t)(carry % APC_BASE));
        if (st != APC_OK) {
            bignum_free(&tmp);
            return st;
        }
        carry /= APC_BASE;
    }

    bignum_normalize(&tmp);
    bignum_free(out);
    *out = tmp;
    return APC_OK;
}

ApcStatus dlist_shift_dec_left(BigNum *n, size_t digits)
{
    if (!n || digits == 0 || bignum_is_zero(n)) {
        return APC_OK;
    }

    size_t full_chunks = digits / APC_BASE_DIGITS;
    size_t rem_digits = digits % APC_BASE_DIGITS;

    for (size_t i = 0; i < full_chunks; i++) {
        ApcStatus st = dlist_push_back(n, 0);
        if (st != APC_OK) {
            return st;
        }
    }

    if (rem_digits > 0) {
        static const data_t pow10[4] = {1, 10, 100, 1000};
        data_t factor = pow10[rem_digits];
        int saved_sign = n->sign;
        size_t saved_scale = n->scale;
        ApcStatus st = dlist_mul_small(n, factor, n);
        if (st != APC_OK) {
            return st;
        }
        n->sign = saved_sign;
        n->scale = saved_scale;
    }
    return APC_OK;
}

ApcStatus bignum_align_scales(const BigNum *a, const BigNum *b,
                              BigNum *a_out, BigNum *b_out, size_t *common_scale)
{
    bignum_init(a_out);
    bignum_init(b_out);

    ApcStatus st = bignum_copy(a, a_out);
    if (st != APC_OK) {
        return st;
    }
    st = bignum_copy(b, b_out);
    if (st != APC_OK) {
        bignum_free(a_out);
        return st;
    }

    size_t max_scale = (a->scale > b->scale) ? a->scale : b->scale;
    if (a->scale < max_scale) {
        st = dlist_shift_dec_left(a_out, max_scale - a->scale);
        if (st != APC_OK) {
            bignum_free(a_out);
            bignum_free(b_out);
            return st;
        }
        a_out->scale = max_scale;
    } else if (b->scale < max_scale) {
        st = dlist_shift_dec_left(b_out, max_scale - b->scale);
        if (st != APC_OK) {
            bignum_free(a_out);
            bignum_free(b_out);
            return st;
        }
        b_out->scale = max_scale;
    }

    if (common_scale) {
        *common_scale = max_scale;
    }
    return APC_OK;
}

int bignum_compare_mag(const BigNum *a, const BigNum *b)
{
    if (a->scale == b->scale) {
        return dlist_compare_raw(a, b);
    }

    BigNum a_al, b_al;
    if (bignum_align_scales(a, b, &a_al, &b_al, NULL) != APC_OK) {
        return 0;
    }
    int cmp = dlist_compare_raw(&a_al, &b_al);
    bignum_free(&a_al);
    bignum_free(&b_al);
    return cmp;
}

int bignum_compare(const BigNum *a, const BigNum *b)
{
    bool az = bignum_is_zero(a);
    bool bz = bignum_is_zero(b);
    if (az && bz) {
        return 0;
    }
    if (az) {
        return (b->sign > 0) ? -1 : 1;
    }
    if (bz) {
        return (a->sign > 0) ? 1 : -1;
    }
    if (a->sign != b->sign) {
        return (a->sign > b->sign) ? 1 : -1;
    }
    int mag_cmp = bignum_compare_mag(a, b);
    return (a->sign > 0) ? mag_cmp : -mag_cmp;
}

void bignum_print_debug(const BigNum *n, FILE *out)
{
    if (!out) {
        out = stdout;
    }
    if (!n || !n->head) {
        fprintf(out, "[empty]\n");
        return;
    }
    fprintf(out, "BigNum(sign=%s, scale=%zu, chunks=%zu): Head -> ",
            (n->sign < 0) ? "-" : "+", n->scale, n->len);
    const Dlist *cur = n->head;
    while (cur != NULL) {
        fprintf(out, "%04d", cur->num);
        cur = cur->next;
        if (cur != NULL) {
            fprintf(out, " <-> ");
        }
    }
    fprintf(out, " -> Tail\n");
}

const char *apc_strerror(ApcStatus status)
{
    switch (status) {
    case APC_OK:
        return "Success";
    case APC_ERR_MEMORY:
        return "Memory allocation failed";
    case APC_ERR_INVALID_INPUT:
        return "Invalid number format";
    case APC_ERR_DIV_BY_ZERO:
        return "Division by zero";
    case APC_ERR_NON_INT_EXP:
        return "Fractional exponents are not supported";
    case APC_ERR_EXP_OVERFLOW:
        return "Exponent is too large (exceeds safety limit)";
    default:
        return "Unknown error";
    }
}
