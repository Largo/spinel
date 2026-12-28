#include <ruby.h>

static VALUE object_class(VALUE self, VALUE object) {
    (void)self;
    return rb_obj_class(object);
}
static VALUE class_name(VALUE self, VALUE klass) {
    (void)self;
    return rb_str_new_cstr(rb_class2name(klass));
}
/* what a class's or module's CLASS_OF is: the class it is of, its name, and whether it is Class or Module */
static VALUE class_of(VALUE self, VALUE object) {
    VALUE klass = CLASS_OF(object), found = rb_ary_new();
    (void)self;
    rb_ary_push(found, klass == rb_class_of(object) ? Qtrue : Qfalse);
    rb_ary_push(found, klass == rb_obj_class(object) ? Qtrue : Qfalse);
    rb_ary_push(found, rb_class_name(klass));
    rb_ary_push(found, rb_class_real(klass));
    rb_ary_push(found, rb_str_new_cstr(rb_class2name(klass)));
    rb_ary_push(found, rb_inspect(klass));
    return found;
}
/* a class method reads its class's variables through CLASS_OF(self), as an instance method does */
static VALUE count(VALUE self) {
    ID id = rb_intern("@@count");
    VALUE klass = CLASS_OF(self);
    if (!RTEST(rb_cvar_defined(klass, id))) return Qnil;
    rb_cvar_set(klass, id, LONG2NUM(NUM2LONG(rb_cvar_get(klass, id)) + 1));
    return rb_cvar_get(klass, id);
}
void Init_object_class(void) {
    VALUE mod = rb_define_module("CextObjectClass");
    rb_define_module_function(mod, "of", object_class, 1);
    rb_define_module_function(mod, "name_of", class_name, 1);
    rb_define_module_function(mod, "class_of", class_of, 1);
    rb_define_method(mod, "count", count, 0);
}
