#include <ruby.h>

/* A class whose objects carry C data and write it for Marshal with marshal_dump, one with _dump, and one with neither */
struct point { long x; VALUE tag; };
static void point_mark(void *p) { rb_gc_mark(((struct point *)p)->tag); }
static const rb_data_type_t point_type = {"MarshalHooks::Point", {point_mark, RUBY_DEFAULT_FREE, 0}, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY};
static VALUE point_alloc(VALUE klass) {
    struct point *p;
    VALUE obj = TypedData_Make_Struct(klass, struct point, &point_type, p);
    p->tag = Qnil;
    return obj;
}
static struct point *point_of(VALUE obj) { struct point *p; TypedData_Get_Struct(obj, struct point, &point_type, p); return p; }
static VALUE point_init(VALUE self, VALUE x, VALUE tag) {
    struct point *p = point_of(self);
    p->x = NUM2LONG(x); p->tag = tag;
    return self;
}
static VALUE point_x(VALUE self) { return LONG2NUM(point_of(self)->x); }
static VALUE point_tag(VALUE self) { return point_of(self)->tag; }
static VALUE point_dump(VALUE self) { return rb_ary_new_from_args(2, point_x(self), point_tag(self)); }
static VALUE point_load(VALUE self, VALUE data) {
    Check_Type(data, T_ARRAY);
    return point_init(self, rb_ary_entry(data, 0), rb_ary_entry(data, 1));
}
static VALUE text_dump(VALUE self, VALUE limit) { (void)limit; return rb_sprintf("%ld", point_of(self)->x); }
static VALUE text_load(VALUE klass, VALUE text) { VALUE args[2]; args[0] = rb_str_to_inum(text, 10, 0); args[1] = Qnil; return rb_class_new_instance(2, args, klass); }

static VALUE define(VALUE m, const char *name) {
    VALUE c = rb_define_class_under(m, name, rb_cObject);
    rb_define_alloc_func(c, point_alloc);
    rb_define_method(c, "initialize", point_init, 2);
    rb_define_method(c, "x", point_x, 0);
    rb_define_method(c, "tag", point_tag, 0);
    return c;
}
void Init_marshal_hooks(void) {
    VALUE m = rb_define_module("MarshalHooks");
    VALUE point = define(m, "Point"), text = define(m, "Text");
    define(m, "Bare");
    rb_define_method(point, "marshal_dump", point_dump, 0);
    rb_define_method(point, "marshal_load", point_load, 1);
    rb_define_method(text, "_dump", text_dump, 1);
    rb_define_singleton_method(text, "_load", text_load, 1);
}
