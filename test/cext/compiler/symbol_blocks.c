/* `&:name`, `&sym` and a boxed Symbol as the block of C's methods, on a receiver
 * of known class, on one that may also be a builtin, and handed on by Ruby. */
#include <ruby.h>

static VALUE each_value(int argc, VALUE *argv, VALUE self) { return rb_yield_values2(argc, argv); }
static VALUE one(int argc, VALUE *argv, VALUE self) { return rb_yield(argc ? argv[0] : rb_str_new_cstr("x")); }

void Init_symbol_blocks(void) {
    VALUE m = rb_define_module("CextSymbols");
    VALUE k = rb_define_class_under(m, "Own", rb_cObject);
    rb_define_singleton_method(m, "y", each_value, -1);
    rb_define_method(k, "go", each_value, -1);
    rb_define_method(k, "then", one, -1);
    rb_define_method(k, "tap", one, -1);
    rb_define_method(k, "gsub", one, -1);
    rb_define_method(k, "sum", one, -1);
    rb_define_method(k, "zip", one, -1);
}
