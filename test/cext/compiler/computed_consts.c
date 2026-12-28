/* Constants whose names the C computes (ox's object mode, which finds a class by the document's text). */
#include <ruby.h>

static VALUE get(VALUE self, VALUE klass, VALUE name) { return rb_const_get(klass, rb_intern_str(name)); }
static VALUE get_at(VALUE self, VALUE klass, VALUE name) { return rb_const_get_at(klass, rb_intern_str(name)); }
static VALUE top(VALUE self, VALUE name) { return rb_const_get(rb_cObject, rb_intern_str(name)); }
static VALUE defined(VALUE self, VALUE klass, VALUE name) {
    return rb_ary_new_from_args(2, rb_const_defined(klass, rb_intern_str(name)) ? Qtrue : Qfalse,
        rb_const_defined_at(klass, rb_intern_str(name)) ? Qtrue : Qfalse);
}

void Init_computed_consts(void) {
    VALUE m = rb_define_module("ComputedConsts");
    rb_define_module_function(m, "top", top, 1);
    rb_define_module_function(m, "get", get, 2);
    rb_define_module_function(m, "get_at", get_at, 2);
    rb_define_module_function(m, "defined", defined, 2);
}
