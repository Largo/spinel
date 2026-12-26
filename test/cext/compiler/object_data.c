/* TypedData of class Object, a class method of a builtin class that only the C names, and __FILE__. */
#include <ruby.h>
#include <string.h>

struct holder { VALUE kept; long touched; };
static int freed;
static void mark(void *p) { rb_gc_mark(((struct holder *)p)->kept); }
static void release(void *p) { ++freed; xfree(p); }
static const rb_data_type_t holder_type = { "holder", { mark, release, NULL, }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY, };
static const rb_data_type_t other_type = { "other", { NULL, NULL, NULL, }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY, };

static VALUE wrap(VALUE self, VALUE kept) {
    struct holder *h;
    VALUE object = TypedData_Make_Struct(rb_cObject, struct holder, &holder_type, h);
    h->kept = kept;
    return object;
}
static VALUE kept(VALUE self, VALUE object) {
    struct holder *h;
    TypedData_Get_Struct(object, struct holder, &holder_type, h);
    ++h->touched;
    return rb_ary_new_from_args(3, h->kept, LONG2NUM(h->touched), ((struct holder *)DATA_PTR(object))->kept);
}
static VALUE types(VALUE self, VALUE object) {
    return rb_ary_new_from_args(4, INT2FIX(rb_type(object) == T_DATA), INT2FIX(RB_TYPE_P(object, T_OBJECT)), rb_obj_class(object),
                                rb_typeddata_is_kind_of(object, &other_type) ? Qtrue : Qfalse);
}
static VALUE wrong(VALUE self, VALUE object) {
    void *p;
    TypedData_Get_Struct(object, void, &other_type, p);
    return Qnil;
}
/* the parser's own state behind a mark function, which the C drops before it returns */
static VALUE on_stack(VALUE self, VALUE block) {
    struct holder h = { rb_str_new_cstr("on the stack"), 0 };
    volatile VALUE guard = TypedData_Wrap_Struct(rb_cObject, &holder_type, &h);
    VALUE answer = rb_funcall(block, rb_intern("call"), 1, h.kept);
    DATA_PTR(guard) = NULL;
    return answer;
}
/* class 0: a buffer that the garbage collector owns while the C fills it */
static VALUE hidden(VALUE self, VALUE block) {
    struct holder *h, *seen;
    volatile VALUE handle = TypedData_Make_Struct(0, struct holder, &holder_type, h);
    volatile VALUE plain = Data_Wrap_Struct(0, NULL, NULL, h);
    h->kept = rb_str_new_cstr("in the buffer");
    rb_funcall(block, rb_intern("call"), 1, Qnil);
    TypedData_Get_Struct(handle, struct holder, &holder_type, seen);
    return rb_ary_new_from_args(3, seen->kept, seen == h ? Qtrue : Qfalse, DATA_PTR(plain) == h ? Qtrue : Qfalse);
}
static VALUE any_freed(VALUE self) { return freed > 0 ? Qtrue : Qfalse; }
static VALUE seed(VALUE self) { return rb_funcall(rb_cRandom, rb_intern("new_seed"), 0); }
static VALUE file(VALUE self) { return rb_str_new_cstr(__FILE__); }

void Init_object_data(void) {
    VALUE m = rb_define_module("ObjectData");
    rb_define_module_function(m, "wrap", wrap, 1);
    rb_define_module_function(m, "kept", kept, 1);
    rb_define_module_function(m, "types", types, 1);
    rb_define_module_function(m, "wrong", wrong, 1);
    rb_define_module_function(m, "on_stack", on_stack, 1);
    rb_define_module_function(m, "hidden", hidden, 1);
    rb_define_module_function(m, "any_freed", any_freed, 0);
    rb_define_module_function(m, "seed", seed, 0);
    rb_define_module_function(m, "file", file, 0);
}
