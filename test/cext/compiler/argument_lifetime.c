/* What a method is given is its own until it returns, whatever becomes of
 * the caller's variables while the block it yields to runs. */
#include <ruby.h>

static VALUE churn(void) {
    VALUE last = Qnil;
    for (int i = 0; i < 2000; i++) { last = rb_ary_new(); rb_ary_push(last, rb_str_new_cstr("something else in its place")); }
    rb_gc_start();
    return last;
}
static VALUE keep(VALUE self, VALUE first, VALUE value) {
    VALUE out = rb_ary_new();
    rb_ary_push(out, rb_yield(first));
    churn();
    rb_ary_push(out, rb_yield(value));
    churn();
    rb_ary_push(out, value);
    return out;
}
static VALUE refuse(VALUE self, VALUE text) {
    rb_yield(Qnil);
    churn();
    rb_raise(rb_eArgError, "no %s", StringValueCStr(text));
    return Qnil;
}

void Init_argument_lifetime(void) {
    VALUE mod = rb_define_module("CextLifetime");
    rb_define_module_function(mod, "keep", keep, 2);
    rb_define_module_function(mod, "refuse", refuse, 1);
}
