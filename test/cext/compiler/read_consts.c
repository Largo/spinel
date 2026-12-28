/* Constants the C names, of a class or module that only the run gives: what each class finds, its ancestors, Object, a
   builtin's own, a miss, and the containers a constant holds, which C writes. */
#include <ruby.h>

static VALUE limit(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("LIMIT")); }
static VALUE inner(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("Inner")); }
static VALUE string(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("String")); }
static VALUE hidden(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("HIDDEN")); }
static VALUE never(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("Never")); }
static VALUE epsilon(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("EPSILON")); }
static VALUE hooked(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("Hooked")); }
static VALUE kind(VALUE self, VALUE klass) { return rb_const_get(klass, rb_intern("KIND")); }
static VALUE add(VALUE self, VALUE klass, VALUE value) {
    VALUE list = rb_const_get(klass, rb_intern("LIST")), table = rb_const_get(klass, rb_intern("TABLE"));
    rb_ary_push(list, value);
    rb_hash_aset(table, value, rb_ary_entry(list, 0));
    return rb_ary_new_from_args(2, list, table);
}

void Init_read_consts(void) {
    VALUE m = rb_define_module("ReadConsts");
    rb_define_module_function(m, "limit", limit, 1);
    rb_define_module_function(m, "inner", inner, 1);
    rb_define_module_function(m, "string", string, 1);
    rb_define_module_function(m, "hidden", hidden, 1);
    rb_define_module_function(m, "never", never, 1);
    rb_define_module_function(m, "epsilon", epsilon, 1);
    rb_define_module_function(m, "hooked", hooked, 1);
    rb_define_module_function(m, "kind", kind, 1);
    rb_define_module_function(m, "add", add, 2);
}
