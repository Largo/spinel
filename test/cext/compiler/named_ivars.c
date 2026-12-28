#include <ruby.h>

/* An extension sets instance variables of any object, by names its source
   writes out and by names it computes, as Oj's object mode does; its own
   objects keep some too */
static ID id_rows;
static VALUE set_rows(VALUE self, VALUE obj, VALUE value) {
    (void)self;
    rb_ivar_set(obj, id_rows, value);
    return obj;
}
static VALUE get_rows(VALUE self, VALUE obj) {
    (void)self;
    return rb_ivar_get(obj, id_rows);
}
static VALUE set_size(VALUE self, VALUE obj, VALUE value) {
    (void)self;
    return rb_iv_set(obj, "@size", value);
}
static VALUE get_size(VALUE self, VALUE obj) {
    (void)self;
    return rb_iv_get(obj, "@size");
}
static VALUE set_named(VALUE self, VALUE obj, VALUE name, VALUE value) {
    (void)self;
    return rb_ivar_set(obj, rb_intern(StringValueCStr(name)), value);
}
static VALUE get_named(VALUE self, VALUE obj, VALUE name) {
    (void)self;
    return rb_ivar_get(obj, rb_intern(StringValueCStr(name)));
}
static VALUE named_p(VALUE self, VALUE obj, VALUE name) {
    (void)self;
    return rb_ivar_defined(obj, rb_intern(StringValueCStr(name)));
}

static const rb_data_type_t box_type = {"NamedBox", {0, 0, 0}, 0, 0, 0};
static VALUE box_alloc(VALUE klass) {
    return TypedData_Wrap_Struct(klass, &box_type, NULL);
}
static VALUE box_init(VALUE self, VALUE value) {
    rb_ivar_set(self, id_rows, value);
    rb_iv_set(self, "@size", INT2FIX(1));
    return self;
}
static VALUE box_rows(VALUE self) {
    return rb_ivar_get(self, id_rows);
}
void Init_named_ivars(void) {
    VALUE mod = rb_define_module("CextNamed");
    VALUE box = rb_define_class_under(mod, "Box", rb_cObject);
    id_rows = rb_intern("@rows");
    rb_define_module_function(mod, "set_rows", set_rows, 2);
    rb_define_module_function(mod, "rows", get_rows, 1);
    rb_define_module_function(mod, "set_size", set_size, 2);
    rb_define_module_function(mod, "size", get_size, 1);
    rb_define_module_function(mod, "set", set_named, 3);
    rb_define_module_function(mod, "get", get_named, 2);
    rb_define_module_function(mod, "set?", named_p, 2);
    rb_define_alloc_func(box, box_alloc);
    rb_define_method(box, "initialize", box_init, 1);
    rb_define_method(box, "rows", box_rows, 0);
}
