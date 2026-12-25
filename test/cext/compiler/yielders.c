#include <ruby.h>

/* A generator's Yielder and the Fiber its block runs in are two objects to C,
 * whichever of them it saw first. */
static VALUE same(VALUE self, VALUE a, VALUE b) { (void)self; return a == b ? Qtrue : Qfalse; }
static VALUE names(VALUE self, VALUE a, VALUE b) {
    (void)self;
    return rb_ary_new_from_args(2, rb_str_new_cstr(rb_obj_classname(a)), rb_str_new_cstr(rb_obj_classname(b)));
}
static VALUE pushed(VALUE self, VALUE yielder, VALUE value) {
    (void)self;
    rb_funcall(yielder, rb_intern("<<"), 1, value);
    return value;
}
static VALUE both(VALUE self, VALUE yielder, VALUE fiber) {
    (void)self;
    VALUE pair = rb_ary_new_from_args(2, yielder, fiber);
    return rb_ary_new_from_args(4, same(self, rb_ary_entry(pair, 0), yielder), same(self, rb_ary_entry(pair, 1), fiber),
                                names(self, rb_ary_entry(pair, 1), rb_ary_entry(pair, 0)), names(self, yielder, fiber));
}
void Init_yielders(void) {
    VALUE mod = rb_define_module("CextYielders");
    rb_define_module_function(mod, "same", same, 2);
    rb_define_module_function(mod, "names", names, 2);
    rb_define_module_function(mod, "pushed", pushed, 2);
    rb_define_module_function(mod, "both", both, 2);
}
