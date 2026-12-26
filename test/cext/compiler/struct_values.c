/* The Struct functions msgpack makes and reads its ExtensionValue with. */
#include <ruby.h>

static VALUE cPair;

static VALUE make(VALUE self, VALUE type, VALUE payload) { return rb_struct_new(cPair, type, payload); }
static VALUE parts(VALUE self, VALUE pair) {
    return rb_ary_new_from_args(2, RSTRUCT_GET(pair, 0), RSTRUCT_GET(pair, 1));
}
/* a Struct of the program's, or a Range, which C reads as one of three elements */
static VALUE elements(VALUE self, VALUE value) {
    VALUE list = rb_ary_new();
    long n = NUM2LONG(rb_struct_size(value));
    for (long i = 0; i < n; i++) {
        rb_ary_push(list, RSTRUCT_GET(value, (int)i));
        rb_ary_push(list, rb_struct_aref(value, LONG2FIX(i - n)));
    }
    return rb_ary_push(list, LONG2FIX(RSTRUCT_LEN(value)));
}
static VALUE element(VALUE self, VALUE value, VALUE at) { return rb_struct_aref(value, at); }

void Init_struct_values(void) {
    VALUE m = rb_define_module("StructValues");
    rb_define_module_function(m, "elements", elements, 1);
    rb_define_module_function(m, "element", element, 2);
    cPair = rb_struct_define(NULL, "type", "payload", NULL);
    rb_define_const(m, "Pair", cPair);
    rb_define_const(m, "VERSION", rb_str_new_cstr("1"));
    rb_define_module_function(m, "make", make, 2);
    rb_define_module_function(m, "parts", parts, 1);
}
