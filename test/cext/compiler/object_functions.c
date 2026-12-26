#include <ruby.h>

/* The private functions every object has, Kernel's and the program's top-level defs, as rb_funcall reaches them,
   Integers of any size read from text, and instances made without initialize. */
static VALUE call1(VALUE self, VALUE name, VALUE value) {
    (void)self;
    return rb_funcall(rb_cObject, rb_to_id(name), 1, value);
}
static VALUE helper(VALUE self, VALUE receiver, VALUE value) {
    (void)self;
    return rb_funcall(receiver, rb_intern("object_helper"), 1, value);
}
static VALUE format2(VALUE self, VALUE receiver, VALUE value) {
    (void)self;
    return rb_funcall(receiver, rb_intern("format"), 2, rb_str_new_cstr("%05d"), value);
}
static VALUE decimal(VALUE self, VALUE text) {
    (void)self;
    return rb_funcall(rb_cObject, rb_intern("Decimal"), 1, text);
}
static VALUE rational(VALUE self, VALUE num, VALUE den) {
    (void)self;
    return rb_funcall(rb_cObject, rb_intern("Rational"), 2, num, den);
}
static VALUE number(VALUE self, VALUE text, VALUE base) {
    (void)self;
    return rb_cstr_to_inum(StringValueCStr(text), NUM2INT(base), 0);
}
static VALUE strict_number(VALUE self, VALUE text, VALUE base) {
    (void)self;
    return rb_str_to_inum(text, NUM2INT(base), 1);
}
static VALUE number_forms(VALUE self, VALUE text, VALUE base) {
    (void)self;
    return rb_ary_new_from_args(2, rb_cstr_to_inum(StringValueCStr(text), NUM2INT(base), 0), rb_str_to_inum(text, NUM2INT(base), 0));
}
static VALUE strict_cstr(VALUE self, VALUE text, VALUE base) {
    (void)self;
    return rb_cstr_to_inum(StringValueCStr(text), NUM2INT(base), 1);
}
static VALUE allocated(VALUE self, VALUE klass) {
    (void)self;
    return rb_obj_alloc(klass);
}
void Init_object_functions(void) {
    VALUE m = rb_define_module("ObjectFunctions");
    rb_define_module_function(m, "call1", call1, 2);
    rb_define_module_function(m, "helper", helper, 2);
    rb_define_module_function(m, "format2", format2, 2);
    rb_define_module_function(m, "decimal", decimal, 1);
    rb_define_module_function(m, "rational", rational, 2);
    rb_define_module_function(m, "number", number, 2);
    rb_define_module_function(m, "strict_number", strict_number, 2);
    rb_define_module_function(m, "number_forms", number_forms, 2);
    rb_define_module_function(m, "strict_cstr", strict_cstr, 2);
    rb_define_module_function(m, "allocated", allocated, 1);
}
