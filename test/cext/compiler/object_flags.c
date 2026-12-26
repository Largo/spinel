#include <ruby.h>

/* prototypes in the old spelling, and the formats of size_t and ptrdiff_t */
static VALUE marked _((VALUE self, VALUE object));
static VALUE sizes __((VALUE self));

static void free_box(void *box) { xfree(box); }
static const rb_data_type_t box_type = {"FlagBox", {0, free_box, 0}, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY};
static VALUE box_alloc(VALUE klass) {
    int *box;
    return TypedData_Make_Struct(klass, int, &box_type, box);
}
/* FL_USER flags stay with the object; a view takes some of another's (numo-narray's na_copy_flags) */
static VALUE mark(VALUE self, VALUE object) {
    (void)self;
    FL_SET(object, FL_USER5 | FL_USER7);
    return object;
}
static VALUE unmark(VALUE self, VALUE object) { (void)self; FL_UNSET(object, FL_USER5); return object; }
static VALUE copy_marks(VALUE self, VALUE from, VALUE to) {
    (void)self;
    RBASIC(to)->flags |= RBASIC(from)->flags & (FL_USER6 | FL_USER7);
    return to;
}
static VALUE marked(VALUE self, VALUE object) {
    (void)self;
    return rb_ary_new_from_args(4, FL_TEST(object, FL_USER5) ? Qtrue : Qfalse, FL_TEST_RAW(object, FL_USER7) ? Qtrue : Qfalse,
                                FL_ANY(object, FL_USER5 | FL_USER7) ? Qtrue : Qfalse, FL_ALL(object, FL_USER5 | FL_USER7) ? Qtrue : Qfalse);
}
static VALUE immediate(VALUE self) {
    (void)self;
    return rb_ary_new_from_args(2, FL_ABLE(INT2FIX(3)) ? Qtrue : Qfalse, FL_TEST(INT2FIX(3), FL_USER5) ? Qtrue : Qfalse);
}
static VALUE type_bits(VALUE self, VALUE object) {
    (void)self;
    VALUE flags = RBASIC(object)->flags;
    return rb_ary_new_from_args(3, (flags & T_MASK) == (VALUE)rb_type(object) ? Qtrue : Qfalse, flags & FL_FREEZE ? Qtrue : Qfalse,
                                RBASIC(object)->klass == rb_obj_class(object) ? Qtrue : Qfalse);
}
static VALUE digit(VALUE self, VALUE number) {
    (void)self;
    switch (number) {
      case INT2FIX(0): return rb_str_new_cstr("zero");
      case INT2FIX(-1): return rb_str_new_cstr("minus one");
      case Qnil: return rb_str_new_cstr("nil");
      default: return Qnil;
    }
}
static VALUE sizes(VALUE self) {
    (void)self;
    size_t size = 12345;
    ptrdiff_t distance = -7;
    return rb_sprintf("%" PRIuSIZE " %" PRIdSIZE " %" PRIxSIZE " %" PRIdPTRDIFF, size, (ssize_t)-2, size, distance);
}

void Init_object_flags(void) {
    VALUE m = rb_define_module("ObjectFlags"), box = rb_define_class_under(m, "Box", rb_cObject);
    rb_define_alloc_func(box, box_alloc);
    rb_define_module_function(m, "mark", mark, 1);
    rb_define_module_function(m, "unmark", unmark, 1);
    rb_define_module_function(m, "copy_marks", copy_marks, 2);
    rb_define_module_function(m, "marked", marked, 1);
    rb_define_module_function(m, "immediate", immediate, 0);
    rb_define_module_function(m, "type_bits", type_bits, 1);
    rb_define_module_function(m, "digit", digit, 1);
    rb_define_module_function(m, "sizes", sizes, 0);
}
