#include "apc.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_passed = 0;
static int g_failed = 0;

static void expect_op(const char *label, const char *sa, const char *op, const char *sb,
                      size_t scale, const char *expected)
{
    BigNum a, b, res;
    bignum_init(&a);
    bignum_init(&b);
    bignum_init(&res);

    ApcStatus st = bignum_from_string(sa, &a);
    if (st != APC_OK) {
        fprintf(stderr, "FAIL [%s]: failed to parse a='%s' (%s)\n",
                label, sa, apc_strerror(st));
        g_failed++;
        return;
    }

    st = bignum_from_string(sb, &b);
    if (st != APC_OK) {
        fprintf(stderr, "FAIL [%s]: failed to parse b='%s' (%s)\n",
                label, sb, apc_strerror(st));
        bignum_free(&a);
        g_failed++;
        return;
    }

    if (strcmp(op, "+") == 0) {
        st = apc_add(&a, &b, &res);
    } else if (strcmp(op, "-") == 0) {
        st = apc_sub(&a, &b, &res);
    } else if (strcmp(op, "*") == 0) {
        st = apc_mul(&a, &b, &res);
    } else if (strcmp(op, "/") == 0) {
        st = apc_div(&a, &b, scale, &res);
    } else if (strcmp(op, "//") == 0) {
        st = apc_int_div(&a, &b, &res);
    } else if (strcmp(op, "%") == 0) {
        st = apc_mod(&a, &b, &res);
    } else if (strcmp(op, "^") == 0) {
        st = apc_pow(&a, &b, scale, &res);
    } else {
        fprintf(stderr, "FAIL [%s]: unknown op '%s'\n", label, op);
        bignum_free(&a);
        bignum_free(&b);
        g_failed++;
        return;
    }

    if (st != APC_OK) {
        fprintf(stderr, "FAIL [%s]: %s %s %s returned error '%s'\n",
                label, sa, op, sb, apc_strerror(st));
        bignum_free(&a);
        bignum_free(&b);
        bignum_free(&res);
        g_failed++;
        return;
    }

    char *actual = bignum_to_string(&res);
    if (!actual || strcmp(actual, expected) != 0) {
        fprintf(stderr, "FAIL [%s]: %s %s %s\n  expected: %s\n  actual  : %s\n",
                label, sa, op, sb, expected, actual ? actual : "(null)");
        g_failed++;
    } else {
        g_passed++;
    }

    free(actual);
    bignum_free(&a);
    bignum_free(&b);
    bignum_free(&res);
}

static void expect_error(const char *label, const char *sa, const char *op, const char *sb,
                         size_t scale, ApcStatus expected_err)
{
    BigNum a, b, res;
    bignum_init(&a);
    bignum_init(&b);
    bignum_init(&res);

    ApcStatus st = bignum_from_string(sa, &a);
    if (st == APC_OK) {
        st = bignum_from_string(sb, &b);
    }
    if (st == APC_OK) {
        if (strcmp(op, "/") == 0) {
            st = apc_div(&a, &b, scale, &res);
        } else if (strcmp(op, "//") == 0) {
            st = apc_int_div(&a, &b, &res);
        } else if (strcmp(op, "%") == 0) {
            st = apc_mod(&a, &b, &res);
        } else if (strcmp(op, "^") == 0) {
            st = apc_pow(&a, &b, scale, &res);
        }
    }

    if (st != expected_err) {
        fprintf(stderr, "FAIL [%s]: expected status %d (%s), got %d (%s)\n",
                label, expected_err, apc_strerror(expected_err), st, apc_strerror(st));
        g_failed++;
    } else {
        g_passed++;
    }

    bignum_free(&a);
    bignum_free(&b);
    bignum_free(&res);
}

static void expect_parse_fail(const char *label, const char *bad)
{
    BigNum n;
    bignum_init(&n);
    ApcStatus st = bignum_from_string(bad, &n);
    if (st != APC_ERR_INVALID_INPUT) {
        fprintf(stderr, "FAIL [%s]: expected parse failure for '%s', got %d\n",
                label, bad, st);
        g_failed++;
    } else {
        g_passed++;
    }
    bignum_free(&n);
}

static void test_pdf_specification_examples(void)
{
    /* PDF Page 2-3 carry & padding examples */
    expect_op("pdf_carry", "9900110012349999", "+", "0012010000239999", 0,
              "9912120012589998");
    expect_op("pdf_zero_pad", "9900001200009999", "+", "0012000000000000", 0,
              "9912001200009999");
    /* Note: PDF Page 3 table has a typo in chunk 2 (prints 9999 instead of 0000 after carry) */
    expect_op("pdf_diff_len_carry", "11219900999900009999", "+", "99990001", 0,
              "11219901000000000000");

    /* PDF Page 4 Fig 1-6 */
    expect_op("pdf_fig1_add",
              "9839018013073709710749047104719074109", "+",
              "074101740107404748484848400000", 0,
              "9839018087175449818153795589567474109");

    expect_op("pdf_fig2_sub",
              "258085582922292020220222737", "-",
              "46464849999494000000000004848494048393939", 0,
              "-46464849999493741914417082556473828171202");

    expect_op("pdf_fig3_mul",
              "1844800000819911010101001018227373", "*",
              "1098401841133133131313335669999900", 0,
              "2026331717422995763707108078552662837274783168010809031193087262700");

    expect_op("pdf_fig4_div",
              "723489682365828683261324790262851045214441399101", "//",
              "801038018301830183030138381811", 0,
              "903190193019301391");

    expect_op("pdf_fig5_mod",
              "933738391391839183913193819389", "%",
              "9810308310831083", 0,
              "5314376719615855");

    expect_op("pdf_fig6_pow",
              "123456", "^", "123", 0,
              "18030210630404480750814092786593857280734268863855968048844015985795"
              "85023608137325021978269698632257308716304364197947589320743503803676"
              "97649814626542926602664707275874269201777743912313197516323690221274"
              "71384589545774873530948433719137325552792827178520638296799898433048"
              "21053509422299706770549408382109369523039394016567561276077785996672"
              "43702814072746219431942293005416411635076021296045493305133645615566"
              "59073596565258793429042547382771993501287009357598778943181804701340"
              "46917957731704057646146460549492988461846782968136255953333116113852"
              "51735244505448443050050547161779229749134489643622579100908331839817"
              "426366854332416");

    /* PDF Page 8 Fig 5.1 Sample Output */
    expect_op("pdf_sample_add",
              "762345678911232344455522", "+", "119835485936279949364", 20,
              "762465514397168624404886");
    expect_op("pdf_sample_sub",
              "762345678911232344455522", "-", "119835485936279949364", 20,
              "762225843425296064506158");
    expect_op("pdf_sample_mul",
              "762345678911232344455522", "*", "119835485936279949364", 20,
              "91356064883750773594387361915825144310188008");
    expect_op("pdf_sample_div",
              "762345678911232344455522", "/", "119835485936279949364", 20,
              "6361.60209936974722456957");
}

static void test_signs_and_regressions(void)
{
    /* Sign combinations for + and - */
    expect_op("add_pos_pos", "5", "+", "3", 0, "8");
    expect_op("add_neg_pos_gt", "-3", "+", "5", 0, "2");
    expect_op("add_neg_pos_lt", "-5", "+", "3", 0, "-2");
    expect_op("add_pos_neg_gt", "5", "+", "-3", 0, "2");
    expect_op("add_pos_neg_lt", "3", "+", "-5", 0, "-2");
    expect_op("add_neg_neg", "-5", "+", "-3", 0, "-8");
    expect_op("add_cancel", "-123456789", "+", "123456789", 0, "0");

    expect_op("sub_pos_pos_gt", "5", "-", "3", 0, "2");
    expect_op("sub_pos_pos_lt", "3", "-", "5", 0, "-2");
    expect_op("sub_pos_neg", "5", "-", "-3", 0, "8");
    expect_op("sub_neg_pos", "-5", "-", "3", 0, "-8");
    expect_op("sub_neg_neg_lt", "-5", "-", "-3", 0, "-2");
    expect_op("sub_neg_neg_gt", "-3", "-", "-5", 0, "2");
    expect_op("sub_neg_neg_eq", "-5", "-", "-5", 0, "0");

    /* Original subtraction infinite loop & wrong comparison regressions */
    expect_op("sub_eq_prefix_lt", "100010001", "-", "100010002", 0, "-1");
    expect_op("sub_eq_prefix_gt", "100010002", "-", "100010001", 0, "1");
    expect_op("sub_eq_prefix_eq", "100010001", "-", "100010001", 0, "0");
    expect_op("sub_head_lt_tail_gt", "10000009", "-", "20000001", 0, "-9999992");
    expect_op("sub_zero_ends_nonzero_mid", "1000050000", "-", "1000000000", 0, "50000");

    /* Original print_list3 & zero-chunk regressions */
    expect_op("pad_10001", "10000", "+", "1", 0, "10001");
    expect_op("pad_10000", "10000", "+", "0", 0, "10000");
    expect_op("zero_plus_zero", "0", "+", "0", 0, "0");
    expect_op("neg_zero_add", "-0", "+", "-0", 0, "0");
    expect_op("mul_trailing_zero_chunk", "10000", "*", "5", 0, "50000");
    expect_op("mul_exact_base", "100", "*", "100", 0, "10000");
    expect_op("mul_mid_zero_chunk", "100000001", "*", "2", 0, "200000002");
    expect_op("mul_neg_zero", "-5", "*", "0", 0, "0");
    expect_op("mul_neg_neg", "-12345", "*", "-67890", 0, "838102050");
    expect_op("mul_carry_exact_10000", "10000", "*", "10000", 0, "100000000");

    /* Division & modulus sign and edge regressions */
    expect_op("div_neg_zero_quot", "-3", "//", "5", 0, "0");
    expect_op("div_neg_pos", "-20", "//", "3", 0, "-6");
    expect_op("div_pos_neg", "20", "//", "-3", 0, "-6");
    expect_op("div_neg_neg", "-20", "//", "-3", 0, "6");
    expect_op("div_single_chunk", "999999999999999999999999", "//", "9", 0,
              "111111111111111111111111");
    expect_op("div_exact_boundary", "9999999999999999", "//", "100000000", 0,
              "99999999");
    expect_op("mod_neg_pos", "-7", "%", "3", 0, "-1");
    expect_op("mod_pos_neg", "7", "%", "-3", 0, "1");
    expect_op("mod_neg_neg", "-7", "%", "-3", 0, "-1");
    expect_op("mod_exact_zero", "-1000000000000", "%", "10000", 0, "0");
}

static void test_decimals_and_powers(void)
{
    expect_op("dec_add", "0.1", "+", "0.2", 0, "0.3");
    expect_op("dec_add_trim", "1.500", "+", "0.500", 0, "2");
    expect_op("dec_sub_small", "0.0001", "-", "0.00025", 0, "-0.00015");
    expect_op("dec_leading_dot", ".5", "+", ".25", 0, "0.75");
    expect_op("dec_trailing_dot", "5.", "*", "2.5", 0, "12.5");
    expect_op("dec_mul_tiny", "-0.0005", "*", "-0.0002", 0, "0.0000001");
    expect_op("dec_div_exact", "10.5", "/", "0.25", 20, "42");
    expect_op("dec_div_repeat", "1", "/", "3", 30, "0.333333333333333333333333333333");
    expect_op("dec_div_neg", "-3", "/", "5", 20, "-0.6");
    expect_op("dec_mod", "5.5", "%", "2", 0, "1.5");
    expect_op("dec_mod_small", "0.75", "%", "0.2", 0, "0.15");

    expect_op("pow_zero_exp", "99999999999999999999", "^", "0", 0, "1");
    expect_op("pow_zero_zero", "0", "^", "0", 0, "1");
    expect_op("pow_zero_pos", "0", "^", "42", 0, "0");
    expect_op("pow_neg_one_odd", "-1", "^", "9999999999999999999999999999999", 0, "-1");
    expect_op("pow_neg_one_even", "-1", "^", "9999999999999999999999999999998", 0, "1");
    expect_op("pow_neg_base_odd", "-2", "^", "11", 0, "-2048");
    expect_op("pow_neg_base_even", "-2", "^", "10", 0, "1024");
    expect_op("pow_dec_base", "1.5", "^", "3", 0, "3.375");
    expect_op("pow_neg_exp", "2", "^", "-3", 20, "0.125");
    expect_op("pow_neg_exp_dec", "0.5", "^", "-2", 20, "4");
    expect_op("pow_int_like_dec_exp", "2", "^", "10.00", 0, "1024");
}

static void test_aliasing_and_errors(void)
{
    /* Verify result aliasing (&a == &result) doesn't corrupt or leak */
    BigNum a;
    bignum_init(&a);
    bignum_from_string("12345678901234567890", &a);
    ApcStatus st = apc_mul(&a, &a, &a);
    char *s = bignum_to_string(&a);
    if (st == APC_OK && s && strcmp(s, "152415787532388367501905199875019052100") == 0) {
        g_passed++;
    } else {
        fprintf(stderr, "FAIL [alias_mul]: got %s\n", s ? s : "(null)");
        g_failed++;
    }
    free(s);
    bignum_free(&a);

    /* Error cases */
    expect_error("err_div_zero", "123", "/", "0", 20, APC_ERR_DIV_BY_ZERO);
    expect_error("err_int_div_zero", "123", "//", "0.000", 0, APC_ERR_DIV_BY_ZERO);
    expect_error("err_mod_zero", "123", "%", "0", 0, APC_ERR_DIV_BY_ZERO);
    expect_error("err_zero_neg_pow", "0", "^", "-1", 20, APC_ERR_DIV_BY_ZERO);
    expect_error("err_frac_exp", "2", "^", "0.5", 20, APC_ERR_NON_INT_EXP);
    expect_error("err_huge_exp", "2", "^", "99999999999999999999999", 0, APC_ERR_EXP_OVERFLOW);

    /* Parse errors */
    expect_parse_fail("parse_empty", "");
    expect_parse_fail("parse_spaces", "   ");
    expect_parse_fail("parse_sign_only", "-");
    expect_parse_fail("parse_dot_only", ".");
    expect_parse_fail("parse_two_dots", "1.2.3");
    expect_parse_fail("parse_alpha", "12a34");
    expect_parse_fail("parse_inner_minus", "12-34");
}

int main(void)
{
    test_pdf_specification_examples();
    test_signs_and_regressions();
    test_decimals_and_powers();
    test_aliasing_and_errors();

    printf("APC test suite: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}
