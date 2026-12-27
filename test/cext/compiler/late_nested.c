/* Methods that a method defines on classes and modules inside others. */
#include <ruby.h>

static VALUE cItem, mDeep;
static VALUE label(VALUE self) { return rb_sprintf("item of %"PRIsVALUE, rb_obj_class(self)); }
static VALUE hidden(VALUE self) { (void)self; return ID2SYM(rb_intern("hidden")); }
static VALUE shown(VALUE self) { return rb_funcall(self, rb_intern("hidden"), 0); }
static VALUE made(VALUE self, VALUE n) { (void)self; return rb_ary_new_from_args(2, n, rb_obj_alloc(cItem)); }
static VALUE each_two(VALUE self) {
    RETURN_ENUMERATOR(self, 0, 0);
    rb_yield(INT2FIX(1));
    return rb_yield(INT2FIX(2));
}
static VALUE setup(VALUE self) {
    (void)self;
    rb_define_method(cItem, "label", label, 0);
    rb_define_private_method(cItem, "hidden", hidden, 0);
    rb_define_method(cItem, "shown", shown, 0);
    rb_define_method(cItem, "each_two", each_two, 0);
    rb_define_singleton_method(cItem, "made", made, 1);
    rb_define_singleton_method(mDeep, "made", made, 1);
    return Qtrue;
}
void Init_late_nested(void) {
    VALUE mod = rb_define_module("LateNested");
    cItem = rb_define_class_under(mod, "Item", rb_cObject);
    mDeep = rb_define_module_under(rb_define_module_under(mod, "Outer"), "Deep");
    rb_define_singleton_method(mod, "setup", setup, 0);
}
