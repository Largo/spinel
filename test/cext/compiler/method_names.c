/* The name of the method that runs: rb_frame_this_func, and the Enumerators
 * of methods called without a block. */
#include <ruby.h>

static VALUE values(VALUE self) { return rb_iv_get(self, "@values"); }
static VALUE initialize(VALUE self, VALUE v) { rb_iv_set(self, "@values", v); return self; }
static VALUE each(VALUE self) {
    RETURN_ENUMERATOR(self, 0, 0);
    VALUE v = values(self);
    for (long i = 0; i < RARRAY_LEN(v); i++) rb_yield(rb_ary_entry(v, i));
    return self;
}
static VALUE each_times(VALUE self, VALUE by) {
    RETURN_ENUMERATOR(self, 1, &by);
    VALUE v = values(self);
    for (long i = 0; i < RARRAY_LEN(v); i++) rb_yield(rb_funcall(rb_ary_entry(v, i), rb_intern("*"), 1, by));
    return Qtrue;
}
static VALUE pairs(VALUE self, VALUE args, VALUE enumerator) {
    rb_iv_set(self, "@asked", rb_obj_class(enumerator));
    return RTEST(args) ? LONG2FIX(RARRAY_LEN(args)) : INT2FIX(0);
}
static VALUE each_pair_of(int argc, VALUE *argv, VALUE self) {
    RETURN_SIZED_ENUMERATOR(self, argc, argv, pairs);
    for (int i = 0; i < argc; i++) rb_yield_values(2, argv[i], INT2FIX(i));
    return INT2FIX(argc);
}
static VALUE count_to(VALUE self, VALUE n) {
    RETURN_ENUMERATOR(self, 1, &n);
    for (long i = 1; i <= NUM2LONG(n); i++) rb_yield(LONG2NUM(i));
    return self;
}
static VALUE name(VALUE self) { return ID2SYM(rb_frame_this_func()); }
static VALUE name_of_any(int argc, VALUE *argv, VALUE self) { return ID2SYM(rb_frame_this_func()); }
/* the name is this method's again when the calls it makes are over, one that raises among them */
static VALUE nested(VALUE self, VALUE object) {
    VALUE inner = rb_funcall(object, rb_intern("who"), 0), yielded = rb_block_given_p() ? rb_yield(object) : Qnil;
    return rb_ary_new3(3, inner, yielded, ID2SYM(rb_frame_this_func()));
}
static VALUE raiser(VALUE object) { return rb_funcall(object, rb_intern("boom"), 0); }
static VALUE after_raise(VALUE self, VALUE object) {
    int state = 0;
    rb_protect(raiser, object, &state);
    rb_set_errinfo(Qnil);
    return rb_ary_new3(2, INT2FIX(state != 0), ID2SYM(rb_frame_this_func()));
}
/* an Enumerator of a method named here, of a builtin's object and of one's own */
static ID id_times;
static VALUE slices(VALUE self, VALUE n) { return rb_enumeratorize(values(self), ID2SYM(rb_intern("each_slice")), 1, &n); }
static VALUE times(VALUE self, VALUE by) { return rb_enumeratorize_with_size(self, ID2SYM(id_times), 1, &by, 0); }
static VALUE asked(VALUE self) { return rb_iv_get(self, "@asked"); }
static VALUE size_of_two(VALUE self, VALUE args, VALUE enumerator) { return INT2FIX(2); }
static VALUE sized(VALUE self) { return SIZED_ENUMERATOR(self, 0, 0, size_of_two); }
static VALUE two(VALUE self) {
    if (!rb_block_given_p()) return sized(self);
    rb_yield(INT2FIX(1));
    rb_yield(INT2FIX(2));
    return ID2SYM(rb_intern("two"));
}
/* in the functions given to a call as its block, the name and the block are those of the method that gives them */
static VALUE in_block(RB_BLOCK_CALL_FUNC_ARGLIST(x, data)) {
    return rb_ary_new3(4, x, data, ID2SYM(rb_frame_this_func()), rb_block_given_p() ? rb_yield(x) : Qnil);
}
static VALUE from_blocks(VALUE self, VALUE list) {
    VALUE mapped = rb_block_call(list, rb_intern("map"), 0, 0, in_block, INT2FIX(1));
    return rb_ary_new3(3, mapped, rb_proc_new(in_block, INT2FIX(2)), ID2SYM(rb_frame_this_func()));
}
static VALUE given(VALUE self) { return rb_block_given_p() ? rb_block_proc() : Qnil; }
void Init_method_names(void) {
    VALUE k = rb_define_class("CextNames", rb_cObject), m = rb_define_module("CextNamesM");
    rb_define_method(k, "initialize", initialize, 1);
    rb_define_method(k, "each", each, 0);
    rb_define_method(k, "each_times", each_times, 1);
    rb_define_method(k, "each_pair_of", each_pair_of, -1);
    rb_define_method(k, "who", name, 0);
    rb_define_method(k, "what?", name_of_any, -1);
    rb_define_method(k, "nested", nested, 1);
    rb_define_method(k, "after_raise", after_raise, 1);
    rb_define_method(k, "given", given, 0);
    rb_define_method(k, "from_blocks", from_blocks, 1);
    id_times = rb_intern("each_times");
    rb_define_method(k, "slices", slices, 1);
    rb_define_method(k, "times", times, 1);
    rb_define_method(k, "asked", asked, 0);
    rb_define_method(k, "two", two, 0);
    rb_define_singleton_method(m, "count_to", count_to, 1);
    rb_define_singleton_method(m, "who=", name_of_any, -1);
}
