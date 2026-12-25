/* What a C method's stub holds before its call has a frame: the receiver's box is allocated there (a Range), and
   finalizers and signals are polled. The answer is made of the receiver, the arguments and what the block gives. */
#include <ruby.h>
static VALUE churn(void) {
    VALUE last = Qnil;
    for (int i = 0; i < 8; i++) { last = rb_ary_new(); rb_ary_push(last, rb_str_new_cstr("in its place")); }
    return last;
}
static VALUE pair(VALUE self, VALUE a) {
    VALUE given = rb_yield(a);
    churn();
    return rb_ary_new3(3, self, a, given);
}
static VALUE same(VALUE self, VALUE a) { churn(); return a; }
static VALUE both(VALUE self, VALUE a, VALUE b) {
    VALUE given = rb_yield_values(2, a, b);
    churn();
    return rb_ary_new3(3, a, b, given);
}
void Init_stub_roots(void) {
    rb_define_method(rb_define_class("Range", rb_cObject), "pair", pair, 1);
    VALUE c = rb_define_class("StubRoots", rb_cObject);
    rb_define_method(c, "same", same, 1);
    rb_define_method(c, "both", both, 2);
}
