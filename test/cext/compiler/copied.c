/* A C initialize that takes a block, a C initialize_copy, and C methods beside a method_missing of the program's. */
#include <ruby.h>
typedef struct { VALUE a, b; } copied_t;
static void mark(void *p) { copied_t *c = p; rb_gc_mark(c->a); rb_gc_mark(c->b); }
static const rb_data_type_t type = {"copied", {mark, RUBY_TYPED_DEFAULT_FREE, 0}, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY};
static copied_t *of(VALUE v) { copied_t *c; TypedData_Get_Struct(v, copied_t, &type, c); return c; }
static VALUE alloc(VALUE klass) {
    copied_t *c;
    VALUE v = TypedData_Make_Struct(klass, copied_t, &type, c);
    c->a = c->b = Qnil;
    return v;
}
static VALUE initialize(VALUE self, VALUE a, VALUE b) {
    copied_t *c = of(self);
    c->a = a;
    c->b = b;
    if (rb_block_given_p()) { VALUE given = rb_yield(b); of(self)->b = given; }
    return self;
}
static VALUE initialize_copy(VALUE self, VALUE from) {
    if (self != from) *of(self) = *of(from);
    return self;
}
static VALUE a(VALUE self) { return of(self)->a; }
static VALUE b(VALUE self) { return of(self)->b; }
static VALUE count(int argc, VALUE *argv, VALUE self) { return INT2FIX(argc); }
void Init_copied(void) {
    VALUE c = rb_define_class("Copied", rb_cObject);
    rb_define_alloc_func(c, alloc);
    rb_define_method(c, "initialize", initialize, 2);
    rb_define_method(c, "initialize_copy", initialize_copy, 1);
    rb_define_method(c, "a", a, 0);
    rb_define_method(c, "b", b, 0);
    rb_define_method(c, "count", count, -1);
}
