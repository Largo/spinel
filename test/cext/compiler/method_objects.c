/* Method objects that reach C, as the block of its methods and as an argument
 * that it calls. */
#include <ruby.h>

static VALUE each_value(int argc, VALUE *argv, VALUE self) { return rb_yield_values2(argc, argv); }
static VALUE call(int argc, VALUE *argv, VALUE self) { return rb_funcallv(argv[0], rb_intern("call"), argc - 1, argv + 1); }
void Init_method_objects(void) {
    VALUE m = rb_define_module("CextMethods");
    rb_define_singleton_method(m, "y", each_value, -1);
    rb_define_singleton_method(m, "call", call, -1);
}
