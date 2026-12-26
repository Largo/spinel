#include <ruby.h>

/* Kernel's private functions, sent to whatever object is at hand */
static VALUE integer(VALUE self, VALUE object, VALUE text) { (void)self; return rb_funcall(object, rb_intern("Integer"), 1, text); }
static VALUE text(VALUE self, VALUE object, VALUE format, VALUE value) {
    (void)self;
    return rb_funcall(object, rb_intern("format"), 2, format, value);
}
static VALUE complex(VALUE self, VALUE re, VALUE im) { (void)self; return rb_funcall(re, rb_intern("Complex"), 2, re, im); }
/* as numo-narray does, with the module's ID for the module */
static VALUE by_id(VALUE self, VALUE re, VALUE im) { (void)self; return rb_funcall(rb_intern("Kernel"), rb_intern("Complex"), 2, re, im); }
static VALUE many_ids(VALUE self, VALUE count) {
    char name[] = "KernelSends..";
    VALUE sum = INT2FIX(0);
    (void)self;
    for (int i = 0; i < NUM2INT(count); i++) {
        name[11] = (char)('a' + i % 26); name[12] = (char)('a' + i / 26);
        sum = rb_funcall(sum, rb_intern("+"), 1, rb_funcall(rb_intern(name), rb_intern("Integer"), 1, INT2FIX(i)));
    }
    return sum;
}
/* a constant found at run time gives the program a const_get of any object */
static VALUE constant(VALUE self, VALUE module, VALUE name) { (void)self; return rb_const_get(module, rb_to_id(name)); }
static VALUE shown(VALUE self, VALUE object, VALUE value) { (void)self; return rb_funcall(object, rb_intern("puts"), 1, value); }

void Init_kernel_sends(void) {
    VALUE m = rb_define_module("KernelSends");
    rb_define_module_function(m, "integer", integer, 2);
    rb_define_module_function(m, "text", text, 3);
    rb_define_module_function(m, "complex", complex, 2);
    rb_define_module_function(m, "by_id", by_id, 2);
    rb_define_module_function(m, "many_ids", many_ids, 1);
    rb_define_module_function(m, "constant", constant, 2);
    rb_define_const(m, "LIMIT", INT2FIX(9));
    rb_define_module_function(m, "shown", shown, 2);
}
