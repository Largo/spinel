/* Numbers read from text: ruby/util.h's digits, and rb_cstr_to_inum and its kin with an Integer of any size. Kernel's
 * conversions are asked of a module the program does not name. */
#include <ruby.h>
#include <ruby/util.h>

static VALUE digits(VALUE self, VALUE text) {
    const char *s = StringValueCStr(text);
    size_t hex_used, oct_used, base_used;
    int overflow;
    unsigned long hex = scan_hex(s, 4, &hex_used), oct = scan_oct(s, 3, &oct_used);
    unsigned long scanned = ruby_scan_digits(s, -1, 36, &base_used, &overflow);
    return rb_ary_new_from_args(8, ULONG2NUM(hex), SIZET2NUM(hex_used), ULONG2NUM(oct), SIZET2NUM(oct_used),
        overflow ? Qtrue : ULONG2NUM(scanned), SIZET2NUM(base_used), rb_str_new_cstr(s + base_used),
        INT2FIX(ruby_digit36_to_number_table[(unsigned char)*StringValueCStr(text)]));
}
static VALUE strtod_of(VALUE self, VALUE text) {
    char *end;
    double value = ruby_strtod(StringValueCStr(text), &end);
    return rb_ary_new_from_args(2, DBL2NUM(value), rb_str_new_cstr(end));
}
/* ruby/util.h makes strtod that function */
static VALUE plain_strtod(VALUE self, VALUE text) {
    char *end;
    double value = strtod(StringValueCStr(text), &end);
    return rb_ary_new_from_args(2, DBL2NUM(value), LONG2NUM(end - StringValueCStr(text)));
}
static VALUE upper_hex(VALUE self, VALUE byte) {
    char out[2] = {ruby_hexdigits[(NUM2INT(byte) >> 4) + 16], ruby_hexdigits[(NUM2INT(byte) & 15) + 16]};
    return rb_str_new(out, 2);
}
static VALUE inum(VALUE self, VALUE text, VALUE base, VALUE strict) {
    return rb_ary_new_from_args(2, rb_str_to_inum(text, NUM2INT(base), RTEST(strict)), rb_cstr_to_inum(StringValueCStr(text), NUM2INT(base), RTEST(strict)));
}
static VALUE inum2(VALUE self, VALUE text) { return rb_cstr2inum(StringValueCStr(text), 10); }
static VALUE converted(VALUE self, VALUE value) { return rb_ary_new_from_args(2, rb_String(value), rb_Array(value)); }
static VALUE toggles(VALUE self) {
    VALUE a = rb_gc_disable(), b = rb_gc_disable(), c = rb_gc_enable(), d = rb_gc_enable();
    return rb_ary_new_from_args(4, a, b, c, d);
}

void Init_text_numbers(void) {
    VALUE m = rb_define_module("TextNumbers");
    rb_define_module_function(m, "digits", digits, 1);
    rb_define_module_function(m, "strtod", strtod_of, 1);
    rb_define_module_function(m, "plain_strtod", plain_strtod, 1);
    rb_define_module_function(m, "upper_hex", upper_hex, 1);
    rb_define_module_function(m, "inum", inum, 3);
    rb_define_module_function(m, "inum2", inum2, 1);
    rb_define_module_function(m, "converted", converted, 1);
    rb_define_module_function(m, "toggles", toggles, 0);
}
