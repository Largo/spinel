/* IDs that reach a call on another way than one variable between rb_intern and rb_funcall. */
#include <ruby.h>

/* an assignment whose value is assigned, passed on, sent or returned */
static ID chained_id, chained_too;
static VALUE chained(VALUE self, VALUE o) { return rb_funcall(o, chained_id, 0); }
static VALUE send_none(VALUE o, ID any) { return rb_funcall(o, any, 0); }
static VALUE passed(VALUE self, VALUE o) { ID up; return send_none(o, up = rb_intern("upcase")); }
static VALUE sent(VALUE self, VALUE o) { ID down; return rb_funcall(o, (down = rb_intern("downcase")), 0); }
static ID answered_id(void) { ID swap; return swap = rb_intern("swapcase"); }
static VALUE answered(VALUE self, VALUE o) { return rb_funcall(o, answered_id(), 0); }

/* parameters that share their name with a variable of another function */
static VALUE send_const(const ID first_id, VALUE o) { return rb_funcall(o, first_id, 1, INT2FIX(2)); }
static VALUE of_const(VALUE self, VALUE o) {
    ID last_id = rb_intern("last");
    return rb_ary_new_from_args(2, send_const(rb_intern("first"), o), rb_funcall(o, last_id, 1, INT2FIX(1)));
}
static VALUE send_register(register ID last_id, VALUE o) { return rb_funcall(o, last_id, 1, INT2FIX(1)); }
static VALUE of_register(VALUE self, VALUE o) {
    ID first_id = rb_intern("take");
    return rb_ary_new_from_args(2, send_register(rb_intern("drop"), o), rb_funcall(o, first_id, 1, INT2FIX(1)));
}
static VALUE send_old(o, old_id) VALUE o; ID old_id; { return rb_funcall(o, old_id, 1, INT2FIX(1)); }
static VALUE of_old(VALUE self, VALUE o) {
    ID old_id = rb_intern("rotate");
    return rb_ary_new_from_args(2, send_old(o, rb_intern("min")), rb_funcall(o, old_id, 1, INT2FIX(2)));
}

/* Enumerators made of a Symbol that a VALUE keeps */
static VALUE sym_pairs, sym_chars;
static VALUE pairs(VALUE self) {
    if (!rb_block_given_p()) return rb_enumeratorize(self, sym_pairs, 0, 0);
    rb_yield_values(2, INT2FIX(1), INT2FIX(2));
    return rb_yield_values(2, INT2FIX(3), INT2FIX(4));
}
static VALUE letters(VALUE self, VALUE o) { return rb_enumeratorize(o, sym_chars, 0, 0); }

/* keywords behind any number of arguments */
static VALUE keywords(int argc, VALUE *argv, VALUE self) {
    return rb_funcallv_kw(argv[0], rb_intern("listed"), argc - 1, argv + 1, RB_PASS_KEYWORDS);
}
static VALUE made(int argc, VALUE *argv, VALUE self) { return rb_class_new_instance_kw(argc - 1, argv + 1, argv[0], RB_PASS_KEYWORDS); }

void Init_open_ids(void) {
    VALUE m = rb_define_module("OpenIds");
    chained_id = chained_too = rb_intern("to_s");
    sym_pairs = ID2SYM(rb_intern("pairs"));
    sym_chars = ID2SYM(rb_intern("each_char"));
    rb_define_module_function(m, "chained", chained, 1);
    rb_define_module_function(m, "passed", passed, 1);
    rb_define_module_function(m, "sent", sent, 1);
    rb_define_module_function(m, "answered", answered, 1);
    rb_define_module_function(m, "of_const", of_const, 1);
    rb_define_module_function(m, "of_register", of_register, 1);
    rb_define_module_function(m, "of_old", of_old, 1);
    rb_define_module_function(m, "pairs", pairs, 0);
    rb_define_module_function(m, "letters", letters, 1);
    rb_define_module_function(m, "keywords", keywords, -1);
    rb_define_module_function(m, "made", made, -1);
}
