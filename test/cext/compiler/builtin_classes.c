#include <ruby.h>
#include <ruby/encoding.h>

/* A builtin class or encoding is one VALUE, wherever C has it from: a global of
 * ruby.h, an argument, the class of an object, the result of a call. */
static VALUE name_of(VALUE self, VALUE klass) {
    (void)self;
    if (klass == rb_cString) return ID2SYM(rb_intern("string"));
    if (klass == rb_cInteger) return ID2SYM(rb_intern("integer"));
    if (klass == rb_cArray) return ID2SYM(rb_intern("array"));
    if (klass == rb_eStandardError) return ID2SYM(rb_intern("standard_error"));
    return Qnil;
}
static VALUE instance_p(VALUE self, VALUE object, VALUE klass) { (void)self; return rb_obj_class(object) == klass ? Qtrue : Qfalse; }
static VALUE made(VALUE self) {
    (void)self;
    VALUE two = INT2FIX(2), text = rb_str_new_cstr("message");
    return rb_ary_new_from_args(5, rb_funcall(rb_cString, rb_intern("new"), 1, text), rb_funcall(rb_cArray, rb_intern("new"), 1, two),
                                rb_class_new_instance(0, NULL, rb_cHash), rb_class_new_instance(1, &text, rb_eArgError),
                                rb_funcall(rb_obj_class(text), rb_intern("new"), 0));
}
static VALUE utf8_p(VALUE self, VALUE encoding) { (void)self; return encoding == rb_enc_from_encoding(rb_utf8_encoding()) ? Qtrue : Qfalse; }
static VALUE binary_p(VALUE self, VALUE encoding) { (void)self; return encoding == rb_enc_from_encoding(rb_ascii8bit_encoding()) ? Qtrue : Qfalse; }
static VALUE utf8_text_p(VALUE self, VALUE text) { return utf8_p(self, rb_funcall(text, rb_intern("encoding"), 0)); }
static VALUE module_p(VALUE self, VALUE mod) { (void)self; return RB_TYPE_P(mod, T_MODULE) ? Qtrue : Qfalse; }
static VALUE held;
static VALUE hold_class(VALUE self, VALUE object) { (void)self; held = rb_obj_class(object); return Qnil; }
static VALUE held_class(VALUE self) { (void)self; return held; }
static VALUE pass(VALUE self, VALUE value) { (void)self; return value; }
void Init_builtin_classes(void) {
    rb_global_variable(&held);
    VALUE mod = rb_define_module("BuiltinClasses");
    rb_define_module_function(mod, "name_of", name_of, 1);
    rb_define_module_function(mod, "instance?", instance_p, 2);
    rb_define_module_function(mod, "made", made, 0);
    rb_define_module_function(mod, "utf8?", utf8_p, 1);
    rb_define_module_function(mod, "binary?", binary_p, 1);
    rb_define_module_function(mod, "utf8_text?", utf8_text_p, 1);
    rb_define_module_function(mod, "module?", module_p, 1);
    rb_define_module_function(mod, "hold_class", hold_class, 1);
    rb_define_module_function(mod, "held_class", held_class, 0);
    rb_define_module_function(mod, "pass", pass, 1);
}
