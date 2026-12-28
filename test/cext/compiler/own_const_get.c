/* rb_const_get and rb_const_defined of a class with a const_get or const_defined? of its own, which they do not call;
   names that are no constant's; and constants written by a path, by `||=` and in a multiple assignment, whose
   containers C writes. */
#include <ruby.h>

static VALUE limit(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("LIMIT")); }
static VALUE by_id(VALUE self, VALUE klass, VALUE name) { return rb_const_get(klass, SYM2ID(name)); }
static VALUE defined_at(VALUE self, VALUE klass, VALUE name) {
    return rb_const_defined_at(klass, SYM2ID(name)) ? Qtrue : Qfalse;
}
static VALUE defined_in(VALUE self, VALUE klass, VALUE name) {
    return rb_const_defined(klass, SYM2ID(name)) ? Qtrue : Qfalse;
}
/* (Ruby text: its const_get is the program's) */
static VALUE asked(VALUE self) { return rb_eval_string("[Probe.const_get(:LIMIT), Probe.const_defined?(:LIMIT, 1)]"); }
/* pushes value on the Array inside the constant's */
static VALUE push_data(VALUE self, VALUE klass, VALUE value) {
    return rb_ary_push(rb_ary_entry(rb_const_get(klass, rb_intern("DATA")), 0), value);
}
static VALUE push_later(VALUE self, VALUE klass, VALUE value) {
    return rb_ary_push(rb_ary_entry(rb_const_get(klass, rb_intern("LATER")), 0), value);
}
static VALUE push_pair(VALUE self, VALUE klass, VALUE value) {
    return rb_ary_push(rb_ary_entry(rb_const_get(klass, rb_intern("PAIR")), 0), value);
}

void Init_own_const_get(void) {
    VALUE m = rb_define_module("OwnConstGet");
    rb_define_module_function(m, "limit", limit, 1);
    rb_define_module_function(m, "by_id", by_id, 2);
    rb_define_module_function(m, "defined_at", defined_at, 2);
    rb_define_module_function(m, "defined_in", defined_in, 2);
    rb_define_module_function(m, "asked", asked, 0);
    rb_define_module_function(m, "push_data", push_data, 2);
    rb_define_module_function(m, "push_later", push_later, 2);
    rb_define_module_function(m, "push_pair", push_pair, 2);
}
