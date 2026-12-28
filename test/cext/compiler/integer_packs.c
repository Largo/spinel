/* An Integer of any size as words, and back: the orders of words and bytes, two's complement, and what does not fit. */
#include <ruby.h>

static int flags_of(VALUE names) {
    int flags = 0;
    const char *s = StringValueCStr(names);
    for (; *s; s++) switch (*s) {
    case 'M': flags |= INTEGER_PACK_MSWORD_FIRST; break;
    case 'L': flags |= INTEGER_PACK_LSWORD_FIRST; break;
    case 'm': flags |= INTEGER_PACK_MSBYTE_FIRST; break;
    case 'l': flags |= INTEGER_PACK_LSBYTE_FIRST; break;
    case 'n': flags |= INTEGER_PACK_NATIVE_BYTE_ORDER; break;
    case '2': flags |= INTEGER_PACK_2COMP; break;
    case '-': flags |= INTEGER_PACK_NEGATIVE; break;
    }
    return flags;
}
static VALUE pack(VALUE self, VALUE v, VALUE words, VALUE size, VALUE names) {
    unsigned char buf[64];
    memset(buf, 0xaa, sizeof buf);
    int sign = rb_integer_pack(v, buf, NUM2SIZET(words), NUM2SIZET(size), 0, flags_of(names));
    return rb_ary_new_from_args(2, INT2FIX(sign), rb_str_new((char *)buf, NUM2LONG(words) * NUM2LONG(size)));
}
static VALUE unpack(VALUE self, VALUE bytes, VALUE size, VALUE names) {
    return rb_integer_unpack(RSTRING_PTR(bytes), RSTRING_LEN(bytes) / NUM2SIZET(size), NUM2SIZET(size), 0, flags_of(names));
}
static VALUE sizes(VALUE self, VALUE v) {
    int bits;
    size_t n = rb_absint_size(v, &bits), rest;
    size_t words = rb_absint_numwords(v, 12, &rest);
    return rb_ary_new_from_args(4, SIZET2NUM(n), INT2FIX(bits), SIZET2NUM(words), SIZET2NUM(rest));
}
void Init_integer_packs(void) {
    VALUE m = rb_define_module("IntegerPacks");
    rb_define_module_function(m, "pack", pack, 4);
    rb_define_module_function(m, "unpack", unpack, 3);
    rb_define_module_function(m, "sizes", sizes, 1);
}
