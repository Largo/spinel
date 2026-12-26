#include <ruby.h>

/* An extension that takes the place of a library's functions when the program calls it: the library's answer until then,
   and in a program that never calls it. */
static VALUE generate(int argc, VALUE *argv, VALUE self) {
    (void)self;
    return rb_sprintf("generated %d %s", argc, rb_obj_classname(argc ? argv[0] : Qnil));
}
static VALUE parse(int argc, VALUE *argv, VALUE self) { (void)self; return argc ? argv[0] : Qnil; }
static VALUE replace(VALUE self) {
    (void)self;
    VALUE json = rb_define_module("JSON");
    rb_undef_method(json, "generate");
    rb_define_module_function(json, "generate", generate, -1);
    rb_undef_method(json, "parse");
    rb_define_module_function(json, "parse", parse, -1);
    return json;
}
void Init_late_beside_library(void) {
    VALUE mod = rb_define_module("LateBesideLibrary");
    rb_define_module_function(mod, "generate", replace, 0);
}
