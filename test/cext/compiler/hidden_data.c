#include <ruby.h>

/* TypedData that is not of a class of its own: hidden from Ruby (class 0), as
   a pool an extension keeps for itself, and of class Object. */
struct pool {
  long taken;
  VALUE last;
};

static VALUE shared = Qnil;
static long freed;

static void pool_mark(void *p) { rb_gc_mark(((struct pool *)p)->last); }
static void pool_free(void *p) {
  freed++;
  xfree(p);
}

static const rb_data_type_t pool_type = { "pool", {pool_mark, pool_free, NULL}, NULL, NULL, RUBY_TYPED_FREE_IMMEDIATELY };
static const rb_data_type_t other_type = { "other", {NULL, NULL, NULL}, NULL, NULL, RUBY_TYPED_FREE_IMMEDIATELY };

static VALUE pool_new(VALUE klass) {
  struct pool *p;
  VALUE v = TypedData_Make_Struct(klass, struct pool, &pool_type, p);
  p->last = Qnil;
  return v;
}

static VALUE take_from(VALUE holder, VALUE note) {
  struct pool *p;
  TypedData_Get_Struct(holder, struct pool, &pool_type, p);
  VALUE before = p->last;
  p->last = rb_sprintf("%ld: %"PRIsVALUE, ++p->taken, note);
  return before;
}

static VALUE take(VALUE self, VALUE note) {
  if (NIL_P(shared)) shared = pool_new(Qfalse);
  return take_from(shared, note);
}

static VALUE handle(VALUE self) { return pool_new(rb_cObject); }
static VALUE take_handle(VALUE self, VALUE holder, VALUE note) { return take_from(holder, note); }
static VALUE is_data(VALUE self, VALUE v) { return RTEST(rb_obj_is_kind_of(v, rb_cObject)) && RB_TYPE_P(v, T_DATA) ? Qtrue : Qfalse; }
static VALUE as_other(VALUE self, VALUE v) { return rb_check_typeddata(v, &other_type) ? Qtrue : Qfalse; }
static VALUE any_freed(VALUE self) { return freed > 0 ? Qtrue : Qfalse; }

void Init_hidden_data(void) {
  VALUE m = rb_define_module("HiddenData");
  rb_gc_register_address(&shared);
  rb_define_singleton_method(m, "take", take, 1);
  rb_define_singleton_method(m, "handle", handle, 0);
  rb_define_singleton_method(m, "take_handle", take_handle, 2);
  rb_define_singleton_method(m, "data?", is_data, 1);
  rb_define_singleton_method(m, "as_other", as_other, 1);
  rb_define_singleton_method(m, "any_freed?", any_freed, 0);
}
