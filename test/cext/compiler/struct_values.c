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

/* a Struct whose initialize does not run, and one of an Array's values */
static VALUE blank(VALUE self, VALUE klass) {
    VALUE s = rb_struct_alloc_noinit(klass);
    if (RSTRUCT_LEN(s) > 1) RSTRUCT_SET(s, 1, rb_str_new_cstr("set"));
    return s;
}
static VALUE alloc(VALUE self, VALUE klass, VALUE values) { return rb_struct_alloc(klass, values); }

/* what Init defines on a Struct a constant holds (cbor's Tagged) */
static VALUE describe(int argc, VALUE *argv, VALUE self) {
    return rb_sprintf("%"PRIsVALUE"=%"PRIsVALUE"/%d", RSTRUCT_GET(self, 0), RSTRUCT_GET(self, 1), argc);
}
static VALUE describe_string(int argc, VALUE *argv, VALUE self) { return rb_sprintf("string %d", argc); }
static VALUE origin(VALUE klass) { return rb_struct_new(klass, INT2FIX(0), INT2FIX(0)); }

void Init_struct_values(void) {
    VALUE m = rb_define_module("StructValues"), plain = rb_define_module_under(m, "Plain"), cPoint, c3d;
    rb_define_module_function(m, "elements", elements, 1);
    rb_define_module_function(m, "element", element, 2);
    cPair = rb_struct_define(NULL, "type", "payload", NULL);
    rb_define_const(m, "Pair", cPair);
    rb_define_const(m, "VERSION", rb_str_new_cstr("1"));
    rb_define_module_function(m, "make", make, 2);
    rb_define_module_function(m, "parts", parts, 1);
    rb_define_module_function(m, "blank", blank, 1);
    rb_define_module_function(m, "alloc", alloc, 2);
    cPoint = rb_struct_define(NULL, "x", "y", NULL);
    rb_define_const(m, "Point", cPoint);
    rb_define_const(m, "Same", cPoint);
    rb_define_method(cPoint, "describe", describe, -1);
    rb_define_singleton_method(cPoint, "origin", origin, 0);
    rb_define_alias(cPoint, "tell", "describe");
    rb_define_const(cPoint, "DIMENSIONS", INT2FIX(2));
    rb_include_module(cPoint, plain);
    c3d = rb_define_class_under(m, "Point3", cPoint);
    rb_define_attr(c3d, "z", 1, 1);
    rb_define_method(rb_cString, "describe", describe_string, -1);
}
