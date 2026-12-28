/* msgpack keeps the encoding indexes it compares Strings by, asked in Init. */
#include <ruby.h>
#include <ruby/encoding.h>

static int utf8, usascii, ascii8bit;

static VALUE indexes(VALUE self) {
    return rb_ary_new_from_args(3, INT2FIX(utf8), INT2FIX(usascii), INT2FIX(ascii8bit));
}
/* the names, since the numbers are CRuby's own: nil for a value without an encoding */
static VALUE names(VALUE self, VALUE values) {
    VALUE out = rb_ary_new();
    for (long i = 0; i < RARRAY_LEN(values); i++) {
        VALUE v = rb_ary_entry(values, i);
        int index = rb_enc_get_index(v);
        rb_encoding *encoding = rb_enc_get(v);
        rb_ary_push(out, index < 0 ? Qnil : rb_str_new_cstr(rb_enc_name(rb_enc_from_index(index))));
        if ((encoding == NULL) != (index < 0)) rb_raise(rb_eRuntimeError, "rb_enc_get and rb_enc_get_index differ");
    }
    return out;
}

void Init_encoding_indexes(void) {
    utf8 = rb_utf8_encindex();
    usascii = rb_usascii_encindex();
    ascii8bit = rb_ascii8bit_encindex();
    rb_define_module_function(rb_define_module("EncodingIndexes"), "indexes", indexes, 0);
    rb_define_module_function(rb_define_module("EncodingIndexes"), "names", names, 1);
}
