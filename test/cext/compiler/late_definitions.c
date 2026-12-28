#include <ruby.h>

/* Methods an extension defines when the program calls one of its methods, as an optional layer over a library is. */
static VALUE error_class = Qnil;
static VALUE twice(VALUE self, VALUE value) { (void)self; return rb_funcall(value, rb_intern("*"), 1, INT2FIX(2)); }
static VALUE label(int argc, VALUE *argv, VALUE self) {
    VALUE text = rb_str_new_cstr("<");
    rb_str_append(text, rb_funcall(self, rb_intern("inspect"), 0));
    for (int i = 0; i < argc; i++) rb_str_append(text, rb_funcall(argv[i], rb_intern("inspect"), 0));
    return rb_str_cat_cstr(text, ">");
}
static VALUE fail(VALUE self) { (void)self; rb_raise(error_class, "from %s", "the layer"); return Qnil; }
static VALUE block(VALUE self) { return rb_yield(self); }
static VALUE none(VALUE self) { return rb_funcall(self, rb_intern("name"), 0); }
static VALUE pair(VALUE self, VALUE a, VALUE b) { (void)self; return rb_ary_new_from_args(2, b, a); }
static void on_objects(VALUE klass) { rb_define_method(klass, "late_label", label, -1); }
static VALUE layer(VALUE self) {
    (void)self;
    VALUE mod = rb_const_defined_at(rb_cObject, rb_intern("LateLayer")) ? rb_const_get_at(rb_cObject, rb_intern("LateLayer"))
                                                                        : rb_define_module("LateLayer");
    error_class = rb_define_class_under(mod, "LayerError", rb_eStandardError);
    rb_undef_method(mod, "twice");
    rb_define_module_function(mod, "twice", twice, 1);
    rb_define_module_function(mod, "fail", fail, 0);
    on_objects(rb_cInteger);
    on_objects(rb_cString);
    on_objects(rb_cNilClass);
    rb_define_method(rb_cObject, "late_any", label, -1);
    rb_define_method(rb_cSymbol, "late_block", block, 0);
    /* (on a module that is there from the start) */
    mod = rb_const_get(rb_cObject, rb_intern("LateDefinitions"));
    rb_define_singleton_method(mod, "none", none, 0);
    rb_define_singleton_method(mod, "pair", pair, 2);
    rb_define_singleton_method(mod, "any", label, -1);
    mod = rb_const_get(rb_cObject, rb_intern("LateLayer"));
    return mod;
}
/* whether each has the method that Object is given, and what it answers */
static VALUE asked(VALUE self, VALUE list) {
    (void)self;
    VALUE answers = rb_ary_new();
    ID id = rb_intern("late_any");
    for (long i = 0; i < RARRAY_LEN(list); i++) {
        VALUE each = rb_ary_entry(list, i);
        rb_ary_push(answers, rb_respond_to(each, id) ? rb_funcall(each, id, 1, INT2FIX(i)) : Qfalse);
    }
    return answers;
}
/* its definitions are never made: the program does not call it */
static VALUE unused(VALUE self) { (void)self; rb_define_method(rb_cFloat, "late_unused", label, -1); return Qnil; }
/* a module function, called on the module, or without a receiver where it is mixed in */
static VALUE mixed(VALUE self) { (void)self; rb_define_method(rb_cArray, "late_mixed", label, -1); return Qtrue; }
static VALUE early(VALUE self) { (void)self; return ID2SYM(rb_intern("early")); }
void Init_late_definitions(void) {
    VALUE mod = rb_define_module("LateDefinitions");
    rb_define_singleton_method(mod, "layer", layer, 0);
    rb_define_singleton_method(mod, "unused", unused, 0);
    rb_define_singleton_method(mod, "early", early, 0);
    rb_define_singleton_method(mod, "asked", asked, 1);
    rb_define_module_function(mod, "mixed", mixed, 0);
}
