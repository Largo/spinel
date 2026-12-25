/* What a block gets of the values that C yields: a Symbol's proc all of
 * them, a Hash as a value and not as keywords, and a Method's parameters
 * whatever it is. */
#include <ruby.h>

static VALUE y(int argc, VALUE *argv, VALUE self) { return rb_yield_values2(argc, argv); }
static VALUE by_call(VALUE self, VALUE a, VALUE b) { return rb_funcall(rb_block_proc(), rb_intern("call"), 2, a, b); }
static VALUE of_block(VALUE self) {
    VALUE block = rb_block_proc();
    return rb_ary_new_from_args(2, rb_funcall(block, rb_intern("arity"), 0), rb_funcall(block, rb_intern("lambda?"), 0));
}
static VALUE collect(RB_BLOCK_CALL_FUNC_ARGLIST(yielded, list)) {
    rb_ary_push(list, rb_ary_new_from_values(argc, argv));
    return Qnil;
}
static VALUE each_of(VALUE self, VALUE object) {
    VALUE list = rb_ary_new();
    rb_block_call(object, rb_intern("each"), 0, NULL, collect, list);
    return list;
}

void Init_block_values(void) {
    VALUE m = rb_define_module("CextYield");
    rb_define_singleton_method(m, "y", y, -1);
    rb_define_singleton_method(m, "by_call", by_call, 2);
    rb_define_singleton_method(m, "of_block", of_block, 0);
    rb_define_singleton_method(m, "each_of", each_of, 1);
}
