/* Strings in encodings other than UTF-8 and ASCII-8BIT, and the table of all. */
#include <ruby.h>
#include <ruby/encoding.h>

static VALUE enc(rb_encoding *e) { return e ? rb_enc_from_encoding(e) : Qnil; }
static VALUE describe(VALUE self, VALUE name) {
    int index = rb_enc_find_index(StringValueCStr(name));
    if (index < 0) return INT2FIX(index);
    rb_encoding *e = rb_enc_from_index(index);
    return rb_ary_new_from_args(7, INT2FIX(index), INT2FIX(rb_enc_to_index(e)), rb_str_new_cstr(rb_enc_name(e)),
                                INT2FIX(rb_enc_mbminlen(e)), INT2FIX(rb_enc_mbmaxlen(e)),
                                rb_enc_asciicompat(e) ? Qtrue : Qfalse, rb_enc_find(StringValueCStr(name)) == e ? Qtrue : Qfalse);
}
static VALUE of(VALUE self, VALUE s) {
    return rb_ary_new_from_args(5, enc(rb_enc_get(s)), INT2FIX(rb_enc_get_index(s)),
                                rb_enc_get(s) == rb_enc_from_index(ENCODING_GET(s)) ? Qtrue : Qfalse,
                                rb_enc_str_asciionly_p(s) ? Qtrue : Qfalse, rb_enc_str_asciicompat_p(s) ? Qtrue : Qfalse);
}
static VALUE associate(VALUE self, VALUE s, VALUE to) { return rb_enc_associate(s, rb_to_encoding(to)); }
static VALUE copy_to(VALUE self, VALUE to, VALUE from) { rb_enc_copy(to, from); return to; }
static VALUE compatible(VALUE self, VALUE a, VALUE b) { return enc(rb_enc_compatible(a, b)); }
static VALUE check(VALUE self, VALUE a, VALUE b) { return enc(rb_enc_check(a, b)); }
static VALUE copies(VALUE self, VALUE s) {
    VALUE other = rb_str_new_cstr("other");
    rb_str_replace(other, s);
    return rb_ary_new_from_args(4, rb_str_dup(s), rb_str_substr(s, 0, 1), rb_str_new_frozen(s), other);
}
static VALUE encode(VALUE self, VALUE s, VALUE to) { return rb_str_encode(s, to, 0, Qnil); }
static VALUE conv(VALUE self, VALUE s, VALUE from, VALUE to) {
    return rb_str_conv_enc(s, NIL_P(from) ? NULL : rb_to_encoding(from), NIL_P(to) ? NULL : rb_to_encoding(to));
}
static VALUE export(VALUE self, VALUE s, VALUE to) { return rb_str_export_to_enc(s, rb_to_encoding(to)); }
static VALUE made(VALUE self, VALUE bytes, VALUE name) {
    rb_encoding *e = rb_to_encoding(name);
    return rb_ary_new_from_args(3, rb_enc_str_new(RSTRING_PTR(bytes), RSTRING_LEN(bytes), e), rb_enc_interned_str(RSTRING_PTR(bytes), RSTRING_LEN(bytes), e),
                                rb_external_str_new_with_enc(RSTRING_PTR(bytes), RSTRING_LEN(bytes), e));
}
static VALUE codepoints(VALUE self, VALUE s) {
    VALUE out = rb_ary_new();
    const char *p = RSTRING_PTR(s), *e = RSTRING_END(s);
    while (p < e) {
        int n = 0;
        rb_ary_push(out, UINT2NUM(rb_enc_codepoint_len(p, e, &n, rb_enc_get(s))));
        p += n;
    }
    return out;
}

void Init_encodings(void) {
    VALUE m = rb_define_module("Encodings");
    rb_define_module_function(m, "describe", describe, 1);
    rb_define_module_function(m, "of", of, 1);
    rb_define_module_function(m, "associate", associate, 2);
    rb_define_module_function(m, "copy_to", copy_to, 2);
    rb_define_module_function(m, "compatible", compatible, 2);
    rb_define_module_function(m, "check", check, 2);
    rb_define_module_function(m, "copies", copies, 1);
    rb_define_module_function(m, "encode", encode, 2);
    rb_define_module_function(m, "conv", conv, 3);
    rb_define_module_function(m, "export", export, 2);
    rb_define_module_function(m, "made", made, 2);
    rb_define_module_function(m, "codepoints", codepoints, 1);
}
