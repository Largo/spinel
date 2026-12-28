/* The functions of lib/sp_cext_api.c that raise or make an exception. */
#include <ruby.h>
#include <ruby/encoding.h>
#include <ruby/io.h>
#include <errno.h>

#define DEF(name, n) rb_define_module_function(m, #name, t_##name, n)

static VALUE t_exc_new_str(VALUE self, VALUE k, VALUE s) { return rb_exc_new_str(k, s); }
static VALUE t_exc_new(VALUE self, VALUE k, VALUE s) { return rb_exc_new(k, RSTRING_PTR(s), RSTRING_LEN(s)); }
static VALUE t_exc_new_cstr(VALUE self, VALUE k) { return rb_exc_new_cstr(k, "from C"); }
static VALUE t_enc_raise(VALUE self, VALUE k, VALUE n) { rb_enc_raise(rb_utf8_encoding(), k, "caf\xc3\xa9 %d of %s", NUM2INT(n), "x"); return Qnil; }
static VALUE t_notimplement(VALUE self) { rb_notimplement(); return Qnil; }
static VALUE t_name_error(VALUE self) { rb_name_error(rb_intern("thing"), "no %s here", "thing"); return Qnil; }
static VALUE t_loaderror(VALUE self) { rb_loaderror("cannot load %s", "it"); return Qnil; }
static VALUE t_eof_error(VALUE self) { rb_eof_error(); return Qnil; }
static VALUE t_syserr_fail(VALUE self, VALUE e, VALUE msg) { rb_syserr_fail(NUM2INT(e), NIL_P(msg) ? NULL : StringValueCStr(msg)); return Qnil; }
static VALUE t_syserr_fail_str(VALUE self, VALUE e, VALUE msg) { rb_syserr_fail_str(NUM2INT(e), msg); return Qnil; }
static VALUE t_syserr_new(VALUE self, VALUE e, VALUE msg) { return rb_syserr_new(NUM2INT(e), NIL_P(msg) ? NULL : StringValueCStr(msg)); }
static VALUE t_syserr_new_str(VALUE self, VALUE e, VALUE msg) { return rb_syserr_new_str(NUM2INT(e), msg); }
static VALUE t_sys_fail(VALUE self, VALUE msg) { errno = ENOENT; rb_sys_fail(NIL_P(msg) ? NULL : StringValueCStr(msg)); return Qnil; }
static VALUE t_sys_fail_str(VALUE self, VALUE msg) { errno = EACCES; rb_sys_fail_str(msg); return Qnil; }
static VALUE t_exit(VALUE self, VALUE status) { rb_exit(NUM2INT(status)); return Qnil; }
static VALUE t_make_exception(int argc, VALUE *argv, VALUE self) { return rb_make_exception(argc, argv); }
static VALUE t_make_backtrace(VALUE self) {
    VALUE list = rb_make_backtrace();
    return RB_TYPE_P(list, T_ARRAY) ? Qtrue : Qfalse;
}
static VALUE t_memerror(VALUE self) { rb_memerror(); return Qnil; }
static VALUE raising(VALUE k) { rb_raise(k, "inside"); return Qnil; }
static VALUE rescued(VALUE data, VALUE e) { return rb_ary_new_from_args(3, data, rb_obj_class(e), rb_funcall(e, rb_intern("message"), 0)); }
/* the error a protected call left, then cleared */
static VALUE t_errinfo(VALUE self, VALUE k) {
    int state = 0;
    rb_protect(raising, k, &state);
    VALUE e = rb_errinfo();
    rb_set_errinfo(Qnil);
    return rb_ary_new_from_args(4, state ? Qtrue : Qfalse, rb_obj_class(e), rb_funcall(e, rb_intern("message"), 0), rb_errinfo());
}
static VALUE t_rescue2(VALUE self, VALUE k) { return rb_rescue2(raising, k, rescued, ID2SYM(rb_intern("data")), rb_eArgError, rb_eKeyError, (VALUE)0); }
static VALUE t_bug_free_errinfo(VALUE self) { return rb_errinfo(); }

void Init_api_errors(void) {
    VALUE m = rb_define_module("ApiErrors");
    DEF(exc_new_str, 2); DEF(exc_new, 2); DEF(exc_new_cstr, 1); DEF(enc_raise, 2); DEF(notimplement, 0); DEF(name_error, 0); DEF(loaderror, 0); DEF(eof_error, 0);
    DEF(syserr_fail, 2); DEF(syserr_fail_str, 2); DEF(syserr_new, 2); DEF(syserr_new_str, 2); DEF(sys_fail, 1); DEF(sys_fail_str, 1);
    DEF(exit, 1); DEF(make_exception, -1); DEF(make_backtrace, 0); DEF(memerror, 0); DEF(errinfo, 1); DEF(rescue2, 1);
    DEF(bug_free_errinfo, 0);
    rb_define_module_function(m, "missing_here", rb_f_notimplement, -1);
}
