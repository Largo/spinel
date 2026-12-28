/* A module's own constant under the name of a builtin class, which the C reads from the module (ox's SyntaxError), and
   constants that hold values, which Init reads (json's Encoding::UTF_8 and JSON::NaN). */
#include <ruby.h>

static VALUE cSyntaxError, utf8, limit;

static VALUE fail(VALUE self, VALUE text) { rb_raise(cSyntaxError, "no: %"PRIsVALUE, text); }
static VALUE of(VALUE self, VALUE klass) {
    return rb_ary_new_from_args(2, rb_const_get(klass, rb_intern("SyntaxError")), rb_const_get_at(klass, rb_intern("Range")));
}
static VALUE values(VALUE self) { return rb_ary_new_from_args(2, utf8, limit); }

void Init_builtin_named_consts(void) {
    VALUE m = rb_define_module("BuiltinNamedConsts");
    cSyntaxError = rb_const_get_at(m, rb_intern("SyntaxError"));
    rb_gc_register_address(&cSyntaxError);
    utf8 = rb_const_get(rb_path2class("Encoding"), rb_intern("UTF_8"));
    rb_gc_register_address(&utf8);
    limit = rb_const_get(m, rb_intern("LIMIT"));
    rb_gc_register_address(&limit);
    rb_define_module_function(m, "values", values, 0);
    rb_define_module_function(m, "fail", fail, 1);
    rb_define_module_function(m, "of", of, 1);
}
