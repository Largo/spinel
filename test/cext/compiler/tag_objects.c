/* A catch and its throw by an object, rb_scan_args with a flag for the keywords, a String of a length still to be filled,
 * characters written and counted, and a module put before a class. */
#include <ruby.h>
#include <ruby/encoding.h>

static VALUE step(RB_BLOCK_CALL_FUNC_ARGLIST(tag, receiver)) { return rb_funcall(receiver, rb_intern("step"), 1, tag); }
static VALUE run(VALUE self, VALUE tag, VALUE receiver) { return rb_catch_obj(tag, step, receiver); }
static VALUE jump(VALUE self, VALUE tag, VALUE value) {
    rb_throw_obj(tag, value);
    return Qnil;
}
static VALUE options(int argc, VALUE *argv, VALUE self) {
    VALUE first, opts;
    int n = rb_scan_args_kw(RB_SCAN_ARGS_LAST_HASH_KEYWORDS, argc, argv, "1:", &first, &opts);
    return rb_ary_new_from_args(3, INT2FIX(n), first, opts);
}
static VALUE filled(VALUE self, VALUE byte, VALUE count) {
    VALUE s = rb_str_tmp_new(NUM2LONG(count));
    memset(RSTRING_PTR(s), NUM2INT(byte), RSTRING_LEN(s));
    return rb_str_new(RSTRING_PTR(s), RSTRING_LEN(s));
}
static VALUE put(VALUE self, VALUE code) {
    char out[8];
    int n = rb_enc_mbcput((OnigCodePoint)NUM2UINT(code), out, rb_utf8_encoding());
    return rb_utf8_str_new(out, n);
}
static VALUE count(VALUE self, VALUE text) {
    const char *p = StringValuePtr(text), *e = p + RSTRING_LEN(text);
    return rb_ary_new_from_args(2, LONG2NUM(rb_enc_strlen(p, e, rb_utf8_encoding())), LONG2NUM(rb_enc_strlen(p, e, rb_ascii8bit_encoding())));
}
static VALUE clean(VALUE self, VALUE text) { return ENC_CODERANGE_CLEAN_P(rb_enc_str_coderange(text)) ? Qtrue : Qfalse; }
static VALUE ahead(VALUE self, VALUE text) { return rb_str_plus(rb_str_new_cstr("ahead of "), text); }
static VALUE deep_enough(VALUE self) { return ruby_stack_check() ? Qfalse : Qtrue; }

void InitVM_tag_objects(void) {
    VALUE m = rb_define_module("TagObjects");
    rb_define_module_function(m, "run", run, 2);
    rb_define_module_function(m, "jump", jump, 2);
    rb_define_module_function(m, "options", options, -1);
    rb_define_module_function(m, "filled", filled, 2);
    rb_define_module_function(m, "put", put, 1);
    rb_define_module_function(m, "count", count, 1);
    rb_define_module_function(m, "clean", clean, 1);
    rb_define_module_function(m, "deep_enough", deep_enough, 0);
    VALUE front = rb_define_module_under(m, "Front"), plain = rb_define_module_under(m, "Plain");
    rb_define_method(front, "greet", ahead, 1);
    rb_prepend_module(plain, front);
}
void Init_tag_objects(void) { InitVM(tag_objects); }
