#include <ruby.h>

static VALUE plain(VALUE self, VALUE v) { rb_warn("plain %d %s", 1, StringValueCStr(v)); return Qtrue; }
static VALUE value(VALUE self, VALUE v) { rb_warn("value %" PRIsVALUE " %+" PRIsVALUE, v, v); return Qtrue; }
static VALUE verbose(VALUE self) { rb_warning("only with -w"); return Qtrue; }
static VALUE category(VALUE self, VALUE v) {
  rb_category_warn(RB_WARN_CATEGORY_DEPRECATED, "old %d", NUM2INT(v));
  rb_category_warn(RB_WARN_CATEGORY_EXPERIMENTAL, "new %d", NUM2INT(v));
  return Qtrue;
}

void Init_warnings(void) {
  VALUE m = rb_define_module("CextWarnings");
  rb_define_module_function(m, "plain", plain, 1);
  rb_define_module_function(m, "value", value, 1);
  rb_define_module_function(m, "verbose", verbose, 0);
  rb_define_module_function(m, "category", category, 1);
}
