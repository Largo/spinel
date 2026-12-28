/* The String and Encoding functions of lib/sp_cext_api.c, one method each. */
#include <ruby.h>
#include <ruby/encoding.h>
#include <stdarg.h>

#define ONE(name) static VALUE t_##name(VALUE self, VALUE a) { return rb_##name(a); }
#define TWO(name) static VALUE t_##name(VALUE self, VALUE a, VALUE b) { return rb_##name(a, b); }
/* bytes and a length, or a C string */
#define MADE(name) \
    static VALUE t_##name(VALUE self, VALUE a) { return rb_##name(RSTRING_PTR(a), RSTRING_LEN(a)); } \
    static VALUE t_##name##_cstr(VALUE self, VALUE a) { return rb_##name##_cstr(NIL_P(a) ? NULL : StringValueCStr(a)); }
#define DEF(name, n) rb_define_module_function(m, #name, t_##name, n)
#define DEF_MADE(name) DEF(name, 1); DEF(name##_cstr, 1)

TWO(str_append) TWO(str_buf_append) TWO(str_concat) TWO(str_times) TWO(str_equal) TWO(str_scrub)
ONE(str_length) ONE(str_inspect) ONE(str_dump) ONE(str_to_str) ONE(str_new_shared) ONE(str_export) ONE(str_to_interned_str)
ONE(str_locktmp) ONE(str_unlocktmp) ONE(get_path) ONE(str_encode_ospath) ONE(obj_encoding) ONE(String)
MADE(interned_str) MADE(usascii_str_new) MADE(external_str_new) MADE(locale_str_new) MADE(filesystem_str_new)

static VALUE t_str_split(VALUE self, VALUE a, VALUE sep) { return rb_str_split(a, StringValueCStr(sep)); }
static VALUE t_str_strlen(VALUE self, VALUE a) { return LONG2NUM(rb_str_strlen(a)); }
static VALUE t_str_offset(VALUE self, VALUE a, VALUE pos) { return LONG2NUM(rb_str_offset(a, NUM2LONG(pos))); }
static VALUE t_str_subseq(VALUE self, VALUE a, VALUE at, VALUE len) { return rb_str_subseq(a, NUM2LONG(at), NUM2LONG(len)); }
static VALUE t_str_cmp(VALUE self, VALUE a, VALUE b) { return INT2FIX(rb_str_cmp(a, b)); }
static VALUE t_str_new_static(VALUE self) { return rb_str_new_static("static bytes", 6); }
static VALUE t_str_new_cstr(VALUE self, VALUE a) { return rb_str_new_cstr(NIL_P(a) ? NULL : StringValueCStr(a)); }
static VALUE t_utf8_str_new_cstr(VALUE self, VALUE a) { return rb_utf8_str_new_cstr(NIL_P(a) ? NULL : StringValueCStr(a)); }
static VALUE t_str_cat_cstr(VALUE self, VALUE a, VALUE b) { return rb_str_cat_cstr(a, NIL_P(b) ? NULL : StringValueCStr(b)); }
static VALUE t_str_format(VALUE self, VALUE fmt, VALUE args) {
    VALUE values[4];
    int n = (int)RARRAY_LEN(args);
    for (int i = 0; i < n && i < 4; i++) values[i] = rb_ary_entry(args, i);
    return rb_str_format(n, values, fmt);
}

static VALUE catv(VALUE s, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    rb_str_vcatf(s, fmt, ap);
    va_end(ap);
    return s;
}
static VALUE t_str_catf(VALUE self, VALUE s, VALUE n) {
    rb_str_catf(s, "[%d %s %5.2f %c]", NUM2INT(n), "text", 1.5, 'x');
    catv(s, "(%ld|%-4s|%04x)", 7L, "ab", 255);
    return s;
}
static VALUE t_enc_sprintf(VALUE self, VALUE v) {
    return rb_ary_new_from_args(2, rb_enc_sprintf(rb_utf8_encoding(), "%s-%d", "a", 5), rb_enc_sprintf(rb_ascii8bit_encoding(), "%" PRIsVALUE "!", v));
}
/* the width and the precision of a VALUE count bytes, in each of the functions that format */
static VALUE t_value_widths(VALUE self, VALUE v) {
    VALUE s = rb_str_new_cstr("");
    rb_enc_associate(s, rb_utf8_encoding());
    rb_str_catf(s, "%10"PRIsVALUE"|%-10"PRIsVALUE"|%.2"PRIsVALUE"|%-6.1"PRIsVALUE"|%*"PRIsVALUE"|%-*"PRIsVALUE"|", v, v, v, v, 7, v, 7, v);
    rb_str_catf(s, "%*.*"PRIsVALUE"|%.*"PRIsVALUE"|%*"PRIsVALUE"|%+9.3"PRIsVALUE"|%1"PRIsVALUE"|%d", 7, 2, v, -1, v, -7, v, v, v, 5);
    return rb_ary_new_from_args(2, s, rb_sprintf("<%-9"PRIsVALUE"%09"PRIsVALUE">", v, v));
}
static VALUE t_raise_widths(VALUE self, VALUE v) { rb_raise(rb_eArgError, "%.3"PRIsVALUE" and %8"PRIsVALUE, v, v); }
static VALUE t_str_catf_value(VALUE self, VALUE s, VALUE v) { return rb_str_catf(s, "%s-%"PRIsVALUE, "\xc3\xa9", v); }
/* a user's variadic function over rb_vsprintf */
static VALUE formatted(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    VALUE s = rb_vsprintf(fmt, ap);
    va_end(ap);
    return s;
}
static VALUE t_vsprintf(VALUE self, VALUE v) { return formatted("%s %+" PRIsVALUE " %" PRIsVALUE " %%", "of", v, v); }

/* what an encoding function answers, as its name */
static VALUE name_of(rb_encoding *e) { return e ? rb_str_new_cstr(rb_enc_name(e)) : Qnil; }
static VALUE t_enc_find(VALUE self, VALUE n) { return name_of(rb_enc_find(StringValueCStr(n))); }
static VALUE t_to_encoding(VALUE self, VALUE v) { return name_of(rb_to_encoding(v)); }
static VALUE t_to_encoding_index(VALUE self, VALUE v) {
    int i = rb_to_encoding_index(v);
    return i < 0 ? Qnil : name_of(rb_enc_from_index(i));
}
static VALUE t_enc_defaults(VALUE self) {
    return rb_ary_new_from_args(5, rb_enc_default_external(), rb_enc_default_internal(), name_of(rb_default_external_encoding()),
                                name_of(rb_locale_encoding()), name_of(rb_filesystem_encoding()));
}
static VALUE t_enc_compatible(VALUE self, VALUE a, VALUE b) { return name_of(rb_enc_compatible(a, b)); }
static VALUE t_enc_check(VALUE self, VALUE a, VALUE b) { return name_of(rb_enc_check(a, b)); }
static VALUE t_enc_copy(VALUE self, VALUE a, VALUE b) { rb_enc_copy(a, b); return a; }
static VALUE t_enc_asciionly(VALUE self, VALUE a) { return rb_enc_str_asciionly_p(a) ? Qtrue : Qfalse; }
static VALUE t_enc_asciicompat(VALUE self, VALUE a) { return rb_enc_str_asciicompat_p(a) ? Qtrue : Qfalse; }
static VALUE t_enc_mbminlen(VALUE self) { return INT2FIX(rb_enc_mbminlen(rb_utf8_encoding()) * 10 + rb_enc_mbminlen(rb_ascii8bit_encoding())); }
static VALUE t_enc_symname(VALUE self, VALUE a) { return rb_enc_symname_p(StringValueCStr(a), rb_utf8_encoding()) ? Qtrue : Qfalse; }
static VALUE t_enc_str_new_cstr(VALUE self, VALUE a) {
    const char *s = NIL_P(a) ? NULL : StringValueCStr(a);
    return rb_ary_new_from_args(2, rb_enc_str_new_cstr(s, rb_utf8_encoding()), rb_enc_str_new_cstr(s, rb_ascii8bit_encoding()));
}
static VALUE t_enc_str_buf_cat(VALUE self, VALUE a, VALUE b) { return rb_enc_str_buf_cat(a, RSTRING_PTR(b), RSTRING_LEN(b), rb_utf8_encoding()); }
static VALUE t_str_conv_enc(VALUE self, VALUE a) {
    return rb_ary_new_from_args(2, rb_str_conv_enc(a, rb_enc_get(a), rb_utf8_encoding()), rb_str_conv_enc(a, rb_enc_get(a), NULL));
}
static VALUE t_external_with_enc(VALUE self, VALUE a) { return rb_external_str_new_with_enc(RSTRING_PTR(a), RSTRING_LEN(a), rb_utf8_encoding()); }
static VALUE t_string_value_ptr(VALUE self, VALUE list) {
    const char *first = StringValuePtr(RARRAY_PTR(list)[0]);
    return rb_str_new_cstr(first);
}

void Init_api_strings(void) {
    VALUE m = rb_define_module("ApiStrings");
    DEF(str_append, 2); DEF(str_buf_append, 2); DEF(str_concat, 2); DEF(str_times, 2); DEF(str_equal, 2); DEF(str_scrub, 2);
    DEF(str_length, 1); DEF(str_inspect, 1); DEF(str_dump, 1); DEF(str_to_str, 1); DEF(str_new_shared, 1); DEF(str_export, 1);
    DEF(str_to_interned_str, 1); DEF(str_locktmp, 1); DEF(str_unlocktmp, 1); DEF(get_path, 1); DEF(str_encode_ospath, 1);
    DEF(obj_encoding, 1); DEF(String, 1);
    DEF_MADE(interned_str); DEF_MADE(usascii_str_new); DEF_MADE(external_str_new); DEF_MADE(locale_str_new); DEF_MADE(filesystem_str_new);
    DEF(str_split, 2); DEF(str_strlen, 1); DEF(str_offset, 2); DEF(str_subseq, 3); DEF(str_cmp, 2); DEF(str_new_static, 0);
    DEF(str_new_cstr, 1); DEF(utf8_str_new_cstr, 1); DEF(str_cat_cstr, 2); DEF(str_format, 2); DEF(str_catf, 2); DEF(enc_sprintf, 1);
    DEF(value_widths, 1); DEF(raise_widths, 1); DEF(str_catf_value, 2);
    DEF(vsprintf, 1); DEF(enc_find, 1); DEF(to_encoding, 1); DEF(to_encoding_index, 1); DEF(enc_defaults, 0); DEF(enc_compatible, 2);
    DEF(enc_check, 2); DEF(enc_copy, 2); DEF(enc_asciionly, 1); DEF(enc_asciicompat, 1); DEF(enc_mbminlen, 0); DEF(enc_symname, 1);
    DEF(enc_str_new_cstr, 1); DEF(enc_str_buf_cat, 2); DEF(str_conv_enc, 1); DEF(external_with_enc, 1); DEF(string_value_ptr, 1);
}
