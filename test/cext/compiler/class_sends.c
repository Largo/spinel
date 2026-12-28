#include <ruby.h>

/* Class methods C sends to builtin classes that the program itself never names. */
static VALUE sends(VALUE self) {
    (void)self;
    VALUE list = rb_ary_new();
    VALUE seed = rb_funcall(rb_cRandom, rb_intern("new_seed"), 0);
    rb_ary_push(list, rb_obj_class(seed));
    rb_ary_push(list, rb_funcall(rb_funcall(rb_cTime, rb_intern("at"), 1, INT2FIX(0)), rb_intern("to_i"), 0));
    rb_ary_push(list, rb_obj_class(rb_funcall(rb_cTime, rb_intern("now"), 0)));
    rb_ary_push(list, rb_funcall(rb_cFile, rb_intern("basename"), 1, rb_str_new_cstr("/a/b.rb")));
    rb_ary_push(list, rb_funcall(rb_cFile, rb_intern("join"), 2, rb_str_new_cstr("a"), rb_str_new_cstr("b")));
    rb_ary_push(list, rb_funcall(rb_cDir, rb_intern("exist?"), 1, rb_str_new_cstr("/")));
    rb_ary_push(list, rb_funcall(rb_cRegexp, rb_intern("escape"), 1, rb_str_new_cstr("a.b")));
    rb_ary_push(list, rb_funcall(rb_cInteger, rb_intern("sqrt"), 1, INT2FIX(17)));
    rb_ary_push(list, rb_funcall(rb_mMath, rb_intern("hypot"), 2, INT2FIX(3), INT2FIX(4)));
    rb_ary_push(list, rb_obj_class(rb_funcall(rb_mProcess, rb_intern("pid"), 0)));
    rb_ary_push(list, rb_funcall(rb_cArray, rb_intern("try_convert"), 1, list) == list ? Qtrue : Qfalse);
    rb_ary_push(list, rb_funcall(rb_cString, rb_intern("try_convert"), 1, INT2FIX(1)));
    rb_ary_push(list, rb_funcall(rb_cHash, rb_intern("try_convert"), 1, rb_hash_new()));
    return list;
}
static VALUE lacking(VALUE self) { (void)self; return rb_funcall(rb_cRandom, rb_intern("pid"), 0); }
void Init_class_sends(void) {
    VALUE mod = rb_define_module("ClassSends");
    rb_define_module_function(mod, "sends", sends, 0);
    rb_define_module_function(mod, "lacking", lacking, 0);
}
