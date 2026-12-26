#include <ruby.h>

/* what C sees of the classes CRuby writes in C and Spinel in Ruby */
static VALUE type_of(VALUE self, VALUE object) {
    (void)self;
    return INT2FIX(rb_type(object));
}
/* a function a library defines on Object, sent to a class */
static VALUE decimal(VALUE self, VALUE text) {
    (void)self;
    return rb_funcall(rb_cObject, rb_intern("BigDecimal"), 1, text);
}
static VALUE again(VALUE self, VALUE object, VALUE value) {
    (void)self;
    rb_funcall(object, rb_intern("initialize"), 1, value);
    return object;
}
/* a name that only a class of a block's body defines is no method of the top level */
static VALUE order(VALUE self, VALUE by, VALUE a, VALUE b) { return rb_funcall(by, rb_intern("compare"), 2, a, b); }

void Init_library_values(void) {
    VALUE mod = rb_define_module("CextLibraryValues");
    rb_define_module_function(mod, "type_of", type_of, 1);
    rb_define_module_function(mod, "decimal", decimal, 1);
    rb_define_module_function(mod, "again", again, 2);
    rb_define_module_function(mod, "order", order, 3);
}
