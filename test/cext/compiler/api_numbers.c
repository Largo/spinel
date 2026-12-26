/* The number functions of lib/sp_cext_api.c, one method each. */
#include <ruby.h>

#define ONE(name) static VALUE t_##name(VALUE self, VALUE a) { return rb_##name(a); }
#define TWO(name) static VALUE t_##name(VALUE self, VALUE a, VALUE b) { return rb_##name(a, b); }
#define DEF(name, n) rb_define_module_function(m, #name, t_##name, n)

ONE(Integer) ONE(Float) ONE(to_int) ONE(to_float) ONE(check_to_int) ONE(check_to_float) ONE(rational_num) ONE(rational_den) ONE(complex_real) ONE(complex_imag)
TWO(Rational) TWO(complex_new)

static VALUE t_int2inum(VALUE self, VALUE a) { return rb_int2inum((intptr_t)NUM2LL(a)); }
static VALUE t_uint2inum(VALUE self, VALUE a) { return rb_uint2inum((uintptr_t)NUM2ULL(a)); }
static VALUE t_str_to_inum(VALUE self, VALUE s, VALUE base, VALUE strict) { return rb_str_to_inum(s, NUM2INT(base), RTEST(strict)); }
static VALUE t_cstr_to_inum(VALUE self, VALUE s, VALUE base, VALUE strict) { return rb_cstr_to_inum(StringValueCStr(s), NUM2INT(base), RTEST(strict)); }
static VALUE t_cstr2inum(VALUE self, VALUE s, VALUE base) { return rb_cstr2inum(StringValueCStr(s), NUM2INT(base)); }
/* a Bignum of a small number, which only rb_big_norm hands to Ruby */
static VALUE t_int2big(VALUE self, VALUE a) { return rb_big_norm(rb_int2big((intptr_t)NUM2LL(a))); }
static VALUE t_uint2big(VALUE self, VALUE a) { return rb_big_norm(rb_uint2big((uintptr_t)NUM2ULL(a))); }
static VALUE t_cmperr(VALUE self, VALUE a, VALUE b) { rb_cmperr(a, b); return Qnil; }
static VALUE t_dbl2big(VALUE self, VALUE d) { return rb_dbl2big(NUM2DBL(d)); }
static VALUE t_big2str(VALUE self, VALUE n, VALUE base) { return rb_big2str(n, NUM2INT(base)); }
static VALUE t_big2dbl(VALUE self, VALUE n) { return DBL2NUM(rb_big2dbl(n)); }
static VALUE t_float_value(VALUE self, VALUE d) { return DBL2NUM(rb_float_value(d)); }
static VALUE t_cstr_to_dbl(VALUE self, VALUE s, VALUE bad) { return DBL2NUM(rb_cstr_to_dbl(StringValueCStr(s), RTEST(bad))); }
static VALUE t_cmpint(VALUE self, VALUE v, VALUE a, VALUE b) { return INT2FIX(rb_cmpint(v, a, b)); }
static VALUE t_big_cmp(VALUE self, VALUE a, VALUE b) { return rb_big_cmp(a, b); }
static VALUE t_absint_numwords(VALUE self, VALUE n, VALUE bits) {
    size_t unused = 0, words = rb_absint_numwords(n, NUM2SIZET(bits), &unused);
    return rb_ary_new_from_args(2, SIZET2NUM(words), SIZET2NUM(unused));
}
static VALUE t_integer_unpack(VALUE self, VALUE bytes, VALUE wordsize) {
    const char *p = RSTRING_PTR(bytes);
    size_t size = NUM2SIZET(wordsize), n = (size_t)RSTRING_LEN(bytes) / size;
    const int order[] = { INTEGER_PACK_LSWORD_FIRST | INTEGER_PACK_LSBYTE_FIRST, INTEGER_PACK_MSWORD_FIRST | INTEGER_PACK_MSBYTE_FIRST,
                          INTEGER_PACK_LSWORD_FIRST | INTEGER_PACK_MSBYTE_FIRST, INTEGER_PACK_MSWORD_FIRST | INTEGER_PACK_NATIVE_BYTE_ORDER };
    VALUE out = rb_ary_new();
    for (int i = 0; i < 4; i++) {
        rb_ary_push(out, rb_integer_unpack(p, n, size, 0, order[i]));
        rb_ary_push(out, rb_integer_unpack(p, n, size, 0, order[i] | INTEGER_PACK_2COMP));
        rb_ary_push(out, rb_integer_unpack(p, n, size, 0, order[i] | INTEGER_PACK_NEGATIVE));
    }
    return out;
}
static VALUE t_integer_pack(VALUE self, VALUE n, VALUE count, VALUE flag) {
    unsigned char buf[32] = { 0 };
    size_t words = NUM2SIZET(count);
    const int twos = RTEST(flag) ? INTEGER_PACK_2COMP : 0;
    int sign = rb_integer_pack(n, buf, words, 1, 0, INTEGER_PACK_LSWORD_FIRST | INTEGER_PACK_LSBYTE_FIRST | twos);
    return rb_ary_new_from_args(2, INT2FIX(sign), rb_str_new((const char *)buf, (long)words));
}
/* the same over words of wordsize bytes, by the flags the program gives */
static VALUE t_integer_pack_by(VALUE self, VALUE n, VALUE count, VALUE wordsize, VALUE flags) {
    unsigned char buf[32] = { 0 };
    size_t words = NUM2SIZET(count), size = NUM2SIZET(wordsize);
    int sign = rb_integer_pack(n, buf, words, size, 0, NUM2INT(flags));
    return rb_ary_new_from_args(2, INT2FIX(sign), rb_str_new((const char *)buf, (long)(words * size)));
}
static VALUE t_integer_unpack_by(VALUE self, VALUE bytes, VALUE count, VALUE wordsize, VALUE flags) {
    return rb_integer_unpack(StringValuePtr(bytes), NUM2SIZET(count), NUM2SIZET(wordsize), 0, NUM2INT(flags));
}
/* the numbers' own macros, by the C type each goes through */
static VALUE t_c_types(VALUE self, VALUE n) {
    return rb_ary_new_from_args(9, PIDT2NUM(NUM2PIDT(n)), UIDT2NUM(NUM2UIDT(n)), GIDT2NUM(NUM2GIDT(n)), MODET2NUM(NUM2MODET(n)), TIMET2NUM(NUM2TIMET(n)),
                                OFFT2NUM(NUM2OFFT(n)), SIZET2NUM(NUM2SIZET(n)), SSIZET2NUM(NUM2SSIZET(n)), DEVT2NUM(NUM2DEVT(n)));
}

void Init_api_numbers(void) {
    VALUE m = rb_define_module("ApiNumbers");
    DEF(Integer, 1); DEF(Float, 1); DEF(to_int, 1); DEF(to_float, 1); DEF(check_to_int, 1); DEF(check_to_float, 1);
    DEF(rational_num, 1); DEF(rational_den, 1); DEF(complex_real, 1); DEF(complex_imag, 1); DEF(Rational, 2); DEF(complex_new, 2);
    DEF(int2inum, 1); DEF(uint2inum, 1); DEF(str_to_inum, 3); DEF(cstr_to_inum, 3); DEF(cstr2inum, 2); DEF(dbl2big, 1); DEF(int2big, 1); DEF(uint2big, 1); DEF(cmperr, 2); DEF(big2str, 2);
    DEF(big2dbl, 1); DEF(float_value, 1); DEF(cstr_to_dbl, 2); DEF(cmpint, 3); DEF(big_cmp, 2); DEF(absint_numwords, 2);
    DEF(integer_unpack, 2); DEF(integer_pack, 3); DEF(integer_pack_by, 4); DEF(integer_unpack_by, 4); DEF(c_types, 1);
}
