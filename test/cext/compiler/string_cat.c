/* Appending C's bytes to a String: rb_str_cat keeps the String's encoding, rb_enc_str_buf_cat asks the bytes'. */
#include <ruby.h>
#include <ruby/encoding.h>

static VALUE start(VALUE kind) {
    if (kind == Qnil) return rb_str_buf_new(1);
    return rb_str_dup(kind);
}
static VALUE cat(VALUE self, VALUE kind, VALUE list) {
    VALUE s = start(kind);
    for (long i = 0; i < RARRAY_LEN(list); i++) {
        VALUE e = rb_ary_entry(list, i);
        rb_str_cat(s, RSTRING_PTR(e), RSTRING_LEN(e));
    }
    return s;
}
/* bytes with other bytes ahead of them, none of which may be read */
static VALUE cat_inner(VALUE self, VALUE kind) {
    static const char raw[] = "\xfe\xfd\x01\xff\x00zz";
    VALUE s = start(kind);
    for (int i = 1; i < 6; i++) rb_str_buf_cat(s, raw + i, 1);
    return s;
}
static VALUE cat_self(VALUE self, VALUE s) { return rb_str_cat(s, RSTRING_PTR(s), RSTRING_LEN(s)); }
static VALUE catf(VALUE self, VALUE kind, VALUE text) {
    VALUE s = start(kind);
    rb_str_catf(s, "<%s|%d>", RSTRING_PTR(text), 7);
    return s;
}
static VALUE catf_value(VALUE self, VALUE kind, VALUE v) { return rb_str_catf(start(kind), "<%" PRIsVALUE ">", v); }
static VALUE append(VALUE self, VALUE kind, VALUE text) { return rb_str_buf_append(start(kind), text); }
static VALUE enc_cat(VALUE self, VALUE kind, VALUE text, VALUE binary) {
    return rb_enc_str_buf_cat(start(kind), RSTRING_PTR(text), RSTRING_LEN(text), RTEST(binary) ? rb_ascii8bit_encoding() : rb_utf8_encoding());
}
static VALUE negative(VALUE self) { return rb_str_cat(rb_str_buf_new(1), "a", -1); }
void Init_string_cat(void) {
    VALUE m = rb_define_module("StringCat");
    rb_define_singleton_method(m, "cat", cat, 2);
    rb_define_singleton_method(m, "cat_inner", cat_inner, 1);
    rb_define_singleton_method(m, "cat_self", cat_self, 1);
    rb_define_singleton_method(m, "catf", catf, 2);
    rb_define_singleton_method(m, "catf_value", catf_value, 2);
    rb_define_singleton_method(m, "append", append, 2);
    rb_define_singleton_method(m, "enc_cat", enc_cat, 3);
    rb_define_singleton_method(m, "negative", negative, 0);
}
