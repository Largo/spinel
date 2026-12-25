/* Init reaches modules and classes the program's Ruby opened before it */
#include <ruby.h>

static VALUE own(VALUE self) { return rb_mod_name(self); }
static VALUE of_instance(VALUE self) { return rb_sprintf("%s's", rb_obj_classname(self)); }

void Init_program_modules(void) {
  VALUE outer = rb_const_get(rb_mKernel, rb_intern("CextOuter"));
  rb_define_singleton_method(outer, "own", own, 0);
  VALUE inner = rb_const_get(outer, rb_intern("Inner"));
  rb_define_singleton_method(inner, "own", own, 0);
  rb_define_method(inner, "of_instance", of_instance, 0);
  VALUE klass = rb_path2class("CextOuter::Inner::Klass");
  rb_define_singleton_method(klass, "own", own, 0);
  rb_define_method(klass, "of_instance", of_instance, 0);
  rb_define_method(rb_path2class("CextPathed::Deep"), "of_instance", of_instance, 0);
}
