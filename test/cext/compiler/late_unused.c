#include <ruby.h>

/* An extension that defines methods when the program calls one of its own, in a program that does not name it. */
static VALUE label(VALUE self) { return rb_funcall(self, rb_intern("inspect"), 0); }
static VALUE parse(VALUE self, VALUE text) { (void)self; return text; }
static VALUE extend_core(VALUE self) {
    rb_define_method(rb_cObject, "late_label", label, 0);
    rb_define_singleton_method(rb_define_module("JSON"), "parse", parse, 1);
    rb_define_singleton_method(rb_define_module("LateUnusedCodec"), "encode", parse, 1);
    return self;
}
static VALUE early(VALUE self) { (void)self; return ID2SYM(rb_intern("early")); }
void Init_late_unused(void) {
    VALUE mod = rb_define_module("LateUnused");
    rb_define_singleton_method(mod, "extend_core", extend_core, 0);
    rb_define_singleton_method(mod, "early", early, 0);
}
