#include <ruby.h>

static VALUE answer(VALUE self) {
    (void)self;
    return INT2FIX(42);
}
/* classes in a builtin one, read in Init and in a method */
static VALUE incompatible;
static VALUE fail_with(VALUE self, VALUE text) { (void)self; rb_raise(incompatible, "%s", StringValueCStr(text)); }
static VALUE nested(VALUE self) {
    (void)self;
    return rb_ary_new_from_args(4, incompatible, rb_const_get(rb_cEncoding, rb_intern("UndefinedConversionError")),
                                rb_const_get(rb_cFile, rb_intern("Stat")), rb_const_get(rb_cThread, rb_intern("Mutex")));
}
static VALUE missing(VALUE self) { (void)self; return rb_const_get(rb_cEncoding, rb_intern("Stat")); }
void Init_const_defined(void) {
    VALUE outer;
    incompatible = rb_const_get(rb_cEncoding, rb_intern("CompatibilityError"));
    if (rb_const_defined(rb_cObject, rb_intern("CextDefinedOuter")))
        outer = rb_const_get_at(rb_cObject, rb_intern("CextDefinedOuter"));
    else
        outer = rb_define_module("CextDefinedOuter");
    rb_define_module_function(outer, "answer", answer, 0);
    rb_define_module_function(outer, "fail_with", fail_with, 1);
    rb_define_module_function(outer, "nested", nested, 0);
    rb_define_module_function(outer, "missing", missing, 0);
    rb_define_const(outer, "STRING_DEFINED", rb_const_defined(rb_cObject, rb_intern("String")) ? Qtrue : Qfalse);
    rb_define_const(outer, "MISSING_DEFINED", rb_const_defined(rb_cObject, rb_intern("CextDefinedMissing")) ? Qtrue : Qfalse);
    rb_define_const(outer, "INNER_BEFORE", rb_const_defined(outer, rb_intern("Inner")) ? Qtrue : Qfalse);
    rb_define_class_under(outer, "Inner", rb_cObject);
    rb_define_const(outer, "INNER_AFTER", rb_const_defined(outer, rb_intern("Inner")) ? Qtrue : Qfalse);
    rb_define_const(outer, "LIMIT_BEFORE", rb_const_defined(outer, rb_intern("LIMIT")) ? Qtrue : Qfalse);
    rb_define_const(outer, "LIMIT", INT2FIX(3));
    rb_define_const(outer, "LIMIT_AFTER", rb_const_defined(outer, rb_intern("LIMIT")) ? Qtrue : Qfalse);
    rb_define_const(rb_cObject, "CEXT_TOP_LIMIT", INT2FIX(4));
    rb_define_const(outer, "TOP_LIMIT_AFTER", rb_const_defined(rb_cObject, rb_intern("CEXT_TOP_LIMIT")) ? Qtrue : Qfalse);
    if (rb_const_defined(outer, rb_intern("LIMIT")))
        rb_define_const(outer, "LIMIT_READ", rb_const_get(outer, rb_intern("LIMIT")));
    rb_define_const(outer, "TOP_LIMIT_READ", rb_const_get_at(rb_cObject, rb_intern("CEXT_TOP_LIMIT")));
}
