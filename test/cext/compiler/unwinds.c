/* A break, throw or return that leaves a block C called inside rb_ensure, rb_rescue or rb_protect. */
#include <ruby.h>
static VALUE body(VALUE a) { return rb_yield(a); }
static VALUE note(VALUE a) { rb_ary_push(a, rb_str_new_cstr("cleanup")); return Qnil; }
static VALUE ensured(VALUE self, VALUE a) { return rb_ensure(body, a, note, a); }
static VALUE fails(VALUE a) { rb_raise(rb_eArgError, "of the cleanup's own"); return a; }
static VALUE rescued(VALUE a, VALUE error) { rb_ary_push(a, rb_obj_class(error)); return Qnil; }
static VALUE busy(VALUE a) {
    int state = 0;
    rb_protect(fails, a, &state);
    rb_set_errinfo(Qnil);
    rb_ary_push(a, state ? Qtrue : Qfalse);
    rb_rescue(fails, a, rescued, a);
    rb_ary_push(a, rb_funcall(a, rb_intern("thrown"), 0));
    return Qnil;
}
static VALUE ensured_busy(VALUE self, VALUE a) { return rb_ensure(body, a, busy, a); }
static VALUE rescue_all(VALUE self, VALUE a) { return rb_rescue2(body, a, rescued, a, rb_eException, (VALUE)0); }
/* swallows whatever leaves the block */
static VALUE swallowed(VALUE self, VALUE a) {
    int state = 0;
    VALUE result = rb_protect(body, a, &state);
    rb_set_errinfo(Qnil);
    return rb_ary_new3(2, state ? Qtrue : Qfalse, result);
}
static VALUE jumped(VALUE self, VALUE a) {
    int state = 0;
    VALUE result = rb_protect(body, a, &state);
    rb_ary_push(a, state ? Qtrue : Qfalse);
    if (state) rb_jump_tag(state);
    return result;
}
void Init_unwinds(void) {
    VALUE m = rb_define_module("CextUnwinds");
    rb_define_singleton_method(m, "ensured", ensured, 1);
    rb_define_singleton_method(m, "ensured_busy", ensured_busy, 1);
    rb_define_singleton_method(m, "rescue_all", rescue_all, 1);
    rb_define_singleton_method(m, "swallowed", swallowed, 1);
    rb_define_singleton_method(m, "jumped", jumped, 1);
}
