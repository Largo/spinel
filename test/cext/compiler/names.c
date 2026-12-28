#include <ruby.h>

/* what a name is the name of, the buffers C asks for by a handle, and the parts of a Range or its step */
static VALUE kinds(VALUE self, VALUE name) {
  (void)self;
  ID id = rb_intern_str(name);
  VALUE out = rb_ary_new();
  if (rb_is_const_id(id)) rb_ary_push(out, ID2SYM(rb_intern("const")));
  if (rb_is_global_id(id)) rb_ary_push(out, ID2SYM(rb_intern("global")));
  if (rb_is_instance_id(id)) rb_ary_push(out, ID2SYM(rb_intern("instance")));
  if (rb_is_class_id(id)) rb_ary_push(out, ID2SYM(rb_intern("class")));
  if (rb_is_local_id(id)) rb_ary_push(out, ID2SYM(rb_intern("local")));
  if (rb_is_attrset_id(id)) rb_ary_push(out, ID2SYM(rb_intern("attrset")));
  return out;
}
static VALUE text(VALUE self, VALUE symbol) { (void)self; return rb_str_cat_cstr(rb_sym_to_s(symbol), "!"); }
static VALUE sum(VALUE self, VALUE count) {
  volatile VALUE one, two;
  long n = NUM2LONG(count), total = 0;
  long *a = rb_alloc_tmp_buffer(&one, n * (long)sizeof(long));
  long *b = rb_alloc_tmp_buffer_with_count(&two, (size_t)n * sizeof(long), (size_t)n);
  (void)self;
  for (long i = 0; i < n; i++) { a[i] = i; b[i] = 2 * i; }
  rb_gc_start();
  for (long i = 0; i < n; i++) total += a[i] + b[i];
  rb_free_tmp_buffer(&one);
  rb_free_tmp_buffer(&two);
  return rb_ary_new_from_args(3, LONG2NUM(total), RTEST(one) ? Qtrue : Qfalse, RTEST(two) ? Qtrue : Qfalse);
}
static VALUE sequence(VALUE self, VALUE value) {
  rb_arithmetic_sequence_components_t parts;
  (void)self;
  if (!rb_arithmetic_sequence_extract(value, &parts)) return Qnil;
  return rb_ary_new_from_args(4, parts.begin, parts.end, parts.step, parts.exclude_end ? Qtrue : Qfalse);
}
void Init_names(void) {
  VALUE m = rb_define_module("Names");
  rb_define_module_function(m, "kinds", kinds, 1);
  rb_define_module_function(m, "text", text, 1);
  rb_define_module_function(m, "sum", sum, 1);
  rb_define_module_function(m, "sequence", sequence, 1);
}
