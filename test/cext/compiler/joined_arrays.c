#include <ruby.h>

/* An object whose shape only method_missing answers, and a method called by a computed name: the program joins two
   Arrays into one slot that C may read */
struct record { VALUE shape; };
static void record_mark(void *p) { rb_gc_mark(((struct record *)p)->shape); }
static const rb_data_type_t record_type = {"JoinedArrays::Record", {record_mark, RUBY_DEFAULT_FREE, 0}, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY};
static VALUE record_alloc(VALUE klass) {
    struct record *r;
    VALUE obj = TypedData_Make_Struct(klass, struct record, &record_type, r);
    r->shape = Qnil;
    return obj;
}
static VALUE record_cast(VALUE klass, VALUE shape) {
    struct record *r;
    VALUE obj;
    if (!RB_TYPE_P(shape, T_ARRAY)) return shape;
    obj = record_alloc(klass);
    TypedData_Get_Struct(obj, struct record, &record_type, r);
    r->shape = shape;
    return obj;
}
static VALUE record_missing(int argc, VALUE *argv, VALUE self) {
    struct record *r;
    TypedData_Get_Struct(self, struct record, &record_type, r);
    if (argc == 1 && argv[0] == ID2SYM(rb_intern("shape"))) return rb_ary_dup(r->shape);
    return rb_ary_new_from_values(argc, argv);
}
static VALUE call(VALUE self, VALUE object, VALUE name, VALUE arg) { (void)self; return rb_funcall(object, rb_to_id(name), 1, arg); }

void Init_joined_arrays(void) {
    VALUE m = rb_define_module("JoinedArrays");
    VALUE base = rb_define_class_under(m, "Base", rb_cObject), record = rb_define_class_under(m, "Record", base);
    rb_define_alloc_func(record, record_alloc);
    rb_define_singleton_method(record, "cast", record_cast, 1);
    rb_define_method(record, "method_missing", record_missing, -1);
    rb_define_module_function(m, "call", call, 3);
}
