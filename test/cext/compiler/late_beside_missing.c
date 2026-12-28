#include <ruby.h>

/* A class with a method_missing of the extension's, beside a method every object has: the program's own at first, then the
   one the extension gives Object. */
static VALUE missing(int argc, VALUE *argv, VALUE self) {
    (void)self;
    return rb_ary_new_from_args(2, ID2SYM(rb_intern("missing")), rb_ary_new_from_values(argc, argv));
}
static VALUE convert(int argc, VALUE *argv, VALUE self) {
    (void)self;
    return rb_ary_new_from_args(2, ID2SYM(rb_intern("late")), rb_ary_new_from_values(argc, argv));
}
static VALUE take_over(VALUE self) {
    rb_define_private_method(rb_cObject, "late_conv", convert, -1);
    return self;
}
static VALUE send_name(int argc, VALUE *argv, VALUE self) {
    (void)self;
    return rb_funcallv(argv[0], SYM2ID(argv[1]), argc - 2, argv + 2);
}
static VALUE asks(VALUE self, VALUE object, VALUE name) {
    (void)self;
    return rb_obj_respond_to(object, SYM2ID(name), 1) ? Qtrue : Qfalse;
}
void Init_late_beside_missing(void) {
    VALUE mod = rb_define_module("LateBesideMissing");
    VALUE cls = rb_define_class_under(mod, "Proxy", rb_cObject);
    rb_define_method(cls, "method_missing", missing, -1);
    rb_define_singleton_method(mod, "take_over", take_over, 0);
    rb_define_singleton_method(mod, "send_name", send_name, -1);
    rb_define_singleton_method(mod, "asks", asks, 2);
}
