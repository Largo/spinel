/* The ID of a one-character operator, spelled as the character. */
#include <ruby.h>

#define OP(x, op, y) rb_funcall((x), (op), 1, (y))
static VALUE each(VALUE self, VALUE a, VALUE b) {
    return rb_ary_new_from_args(8, rb_funcall(a, '+', 1, b), rb_funcall(a, '-', 1, b), rb_funcall(a, '*', 1, b), rb_funcall(a, '/', 1, b),
                                rb_funcall(a, '%', 1, b), rb_funcall(a, '<', 1, b), rb_funcall(a, '>', 1, b), OP(a, '+', OP(b, '*', a)));
}
static VALUE bits(VALUE self, VALUE a, VALUE b) {
    return rb_ary_new_from_args(5, rb_funcall(a, '&', 1, b), rb_funcall(a, '|', 1, b), rb_funcall(a, '^', 1, b), rb_funcall(a, '~', 0), rb_funcall(a, '!', 0));
}
static VALUE chosen(VALUE self, VALUE a, VALUE b, VALUE minus) {
    ID op = '+';
    if (RTEST(minus)) op = '-';
    return rb_assoc_new(rb_funcall(a, op, 1, b), rb_funcallv(a, RTEST(minus) ? '-' : '+', 1, &b));
}
static VALUE same(VALUE self) {
    return rb_ary_new_from_args(5, rb_intern("+") == '+' ? Qtrue : Qfalse, SYM2ID(ID2SYM(rb_intern("<"))) == '<' ? Qtrue : Qfalse, ID2SYM('*'),
                                rb_str_new_cstr(rb_id2name('%')), rb_intern("+@") == '+' ? Qtrue : Qfalse);
}
static VALUE is_op(VALUE self, VALUE sym) { return SYM2ID(sym) == '/' ? Qtrue : Qfalse; }
static VALUE takes(VALUE self, VALUE v) { return rb_respond_to(v, '-') ? Qtrue : Qfalse; }

void Init_operator_ids(void) {
    VALUE m = rb_define_module("OperatorIds");
    rb_define_singleton_method(m, "each", each, 2);
    rb_define_singleton_method(m, "bits", bits, 2);
    rb_define_singleton_method(m, "chosen", chosen, 3);
    rb_define_singleton_method(m, "same", same, 0);
    rb_define_singleton_method(m, "op?", is_op, 1);
    rb_define_singleton_method(m, "takes?", takes, 1);
}
