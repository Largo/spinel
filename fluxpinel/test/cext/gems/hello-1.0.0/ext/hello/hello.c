/* hello.c -- a C extension as a gem has it, for test/cext.rb. */
#include <ruby.h>
#include <ctype.h>
void Init_hello_more(VALUE);
typedef struct { long n; } counter;
static void counter_free(void *p) { xfree(p); }
static const rb_data_type_t counter_type = { "counter", { 0, counter_free, 0 }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static VALUE counter_alloc(VALUE klass) { counter *c; return TypedData_Make_Struct(klass, counter, &counter_type, c); }
static VALUE counter_init(int argc, VALUE *argv, VALUE self) {
  counter *c; TypedData_Get_Struct(self, counter, &counter_type, c);
  VALUE start; rb_scan_args(argc, argv, "01", &start);
  c->n = NIL_P(start) ? 0 : NUM2LONG(start);
  return self;
}
static VALUE counter_incr(VALUE self) { counter *c; TypedData_Get_Struct(self, counter, &counter_type, c); return LONG2NUM(++c->n); }
static VALUE counter_each(VALUE self) {
  counter *c; TypedData_Get_Struct(self, counter, &counter_type, c);
  for (long i = 0; i < c->n; i++) rb_yield(LONG2NUM(i));
  return self;
}
static VALUE hello_greet(VALUE mod, VALUE name) {
  Check_Type(name, T_STRING);
  VALUE s = rb_str_new_cstr("Hello, ");
  rb_str_append(s, name);
  return s;
}
static VALUE hello_boom(VALUE mod) { rb_raise(rb_eArgError, "boom %d", 42); return Qnil; }
static VALUE hello_h(VALUE mod, VALUE ary) {
  VALUE h = rb_hash_new();
  for (long i = 0; i < RARRAY_LEN(ary); i++) rb_hash_aset(h, rb_ary_entry(ary, i), LONG2NUM(i));
  return h;
}
void Init_hello(void) {
  VALUE m = rb_define_module("Hello");
  rb_define_singleton_method(m, "greet", hello_greet, 1);
  rb_define_singleton_method(m, "boom", hello_boom, 0);
  rb_define_singleton_method(m, "index", hello_h, 1);
  VALUE c = rb_define_class_under(m, "Counter", rb_cObject);
  rb_define_alloc_func(c, counter_alloc);
  rb_define_method(c, "initialize", counter_init, -1);
  rb_define_method(c, "incr", counter_incr, 0);
  rb_define_method(c, "each", counter_each, 0);
  rb_include_module(c, rb_mEnumerable);
  rb_define_const(m, "VERSION", rb_str_new_cstr("1.0"));
  Init_hello_more(m);
}

/* ---- calls back into Ruby ---- */
static VALUE sum_i(RB_BLOCK_CALL_FUNC_ARGLIST(x, acc)) {
  long *n = (long *)acc;
  *n += NUM2LONG(x);
  return Qnil;
}
static VALUE hello_sum(VALUE mod, VALUE list) {
  long n = 0;
  rb_block_call(list, rb_intern("each"), 0, NULL, sum_i, (VALUE)&n);
  return LONG2NUM(n);
}
static VALUE call_to_s(VALUE v) { return rb_funcall(v, rb_intern("to_str"), 0); }
static VALUE hello_try(VALUE mod, VALUE v) {
  int state = 0;
  VALUE r = rb_protect(call_to_s, v, &state);
  if (state) {
    VALUE e = rb_errinfo();
    rb_set_errinfo(Qnil);
    return rb_obj_class(e);
  }
  return r;
}
static VALUE body(VALUE v) { return rb_yield(v); }
static VALUE cleanup(VALUE list) { rb_ary_push(list, ID2SYM(rb_intern("ensured"))); return Qnil; }
static VALUE hello_ensure(VALUE mod, VALUE list) { return rb_ensure(body, list, cleanup, list); }
static VALUE hello_upcase(VALUE mod, VALUE s) {
  StringValue(s);
  VALUE out = rb_str_new(RSTRING_PTR(s), RSTRING_LEN(s));
  char *p = RSTRING_PTR(out);
  for (long i = 0; i < RSTRING_LEN(out); i++) p[i] = (char)toupper((unsigned char)p[i]);
  return out;
}
static VALUE hello_big(VALUE mod, VALUE n) { return rb_funcall(n, rb_intern("*"), 1, ULL2NUM(18446744073709551615ULL)); }
static VALUE hello_features(VALUE mod) {
  VALUE a = rb_ary_new();
#ifdef HAVE_RB_HASH_NEW_CAPA
  rb_ary_push(a, rb_str_new_cstr("rb_hash_new_capa"));
#endif
#ifdef HAVE_RB_NO_SUCH_FUNCTION
  rb_ary_push(a, rb_str_new_cstr("rb_no_such_function"));
#endif
#ifdef HAVE_STRNLEN
  rb_ary_push(a, rb_str_new_cstr("strnlen"));
#endif
#ifdef HAVE_MEMMEM
  rb_ary_push(a, rb_str_new_cstr("memmem"));
#endif
#ifdef SIZEOF_LONG_LONG
  rb_ary_push(a, INT2FIX(SIZEOF_LONG_LONG));
#endif
  return a;
}
/* StringValuePtr converts, and leaves the String in the variable */
static VALUE hello_path(VALUE mod, VALUE v) {
  const char *p = StringValuePtr(v);
  return rb_ary_new_from_args(2, rb_str_new_cstr(p), LONG2NUM(RSTRING_LEN(v)));
}
void Init_hello_more(VALUE m) {
  rb_define_singleton_method(m, "path", hello_path, 1);
  rb_define_singleton_method(m, "sum", hello_sum, 1);
  rb_define_singleton_method(m, "try_to_str", hello_try, 1);
  rb_define_singleton_method(m, "with_ensure", hello_ensure, 1);
  rb_define_singleton_method(m, "upcase", hello_upcase, 1);
  rb_define_singleton_method(m, "big", hello_big, 1);
  rb_define_singleton_method(m, "features", hello_features, 0);
}
