#include <ruby.h>

/* What keeps a VALUE that C holds in a struct: the data object the struct
 * belongs to, or the call whose frame it is in. */

/* A data object whose stores go through the write barrier. */
typedef struct { VALUE value; } box_t;
static void box_mark(void *data) { rb_gc_mark(((box_t *)data)->value); }
static const rb_data_type_t box_type = {
    "held_values_box", { box_mark, RUBY_TYPED_DEFAULT_FREE, NULL, }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY | RUBY_TYPED_WB_PROTECTED,
};
static VALUE box_alloc(VALUE klass) {
    box_t *box;
    VALUE self = TypedData_Make_Struct(klass, box_t, &box_type, box);
    box->value = Qnil;
    return self;
}
static VALUE box_put(VALUE self, VALUE value) {
    box_t *box;
    TypedData_Get_Struct(self, box_t, &box_type, box);
    RB_OBJ_WRITE(self, &box->value, value);
    return self;
}
static VALUE box_get(VALUE self) {
    box_t *box;
    TypedData_Get_Struct(self, box_t, &box_type, box);
    return box->value;
}

/* A protected body that hands its result out through a struct of the caller's
 * frame. */
typedef struct { VALUE source, made, seen; int leave; } work_t;
static void churn(VALUE source) {
    rb_gc_start();
    for (int i = 0; i < 200; i++) rb_str_plus(source, rb_str_new_cstr(" junk junk junk junk"));
}
static VALUE body(VALUE argument) {
    work_t *work = (work_t *)argument;
    work->made = rb_str_plus(work->source, rb_str_new_cstr(" made in the body"));
    if (work->leave) rb_raise(rb_eRuntimeError, "the body failed");
    return Qnil;
}
static VALUE cleanup(VALUE argument) {
    work_t *work = (work_t *)argument;
    churn(work->source);
    work->seen = rb_str_plus(work->made, rb_str_new_cstr(", seen by the cleanup"));
    return Qnil;
}
static VALUE body_and_cleanup(VALUE argument) { return rb_ensure(body, argument, cleanup, argument); }
static VALUE after_protect(VALUE self, VALUE source) {
    (void)self;
    work_t work = { source, Qnil, Qnil, 0 };
    int state = 0;
    rb_protect(body, (VALUE)&work, &state);
    if (state) rb_jump_tag(state);
    churn(source);
    return work.made;
}
static VALUE after_ensure(VALUE self, VALUE source) {
    (void)self;
    work_t work = { source, Qnil, Qnil, 0 };
    body_and_cleanup((VALUE)&work);
    return work.seen;
}
static VALUE after_raise(VALUE self, VALUE source) {
    (void)self;
    work_t work = { source, Qnil, Qnil, 1 };
    int state = 0;
    rb_protect(body_and_cleanup, (VALUE)&work, &state);
    if (!state) return Qnil;
    rb_set_errinfo(Qnil);
    churn(source);
    return rb_ary_new_from_args(2, work.made, work.seen);
}
static VALUE catch_body(RB_BLOCK_CALL_FUNC_ARGLIST(tag, argument)) {
    (void)tag; (void)argc; (void)argv; (void)blockarg;
    work_t *work = (work_t *)argument;
    work->made = rb_str_plus(work->source, rb_str_new_cstr(" made under a catch"));
    if (work->leave) rb_throw("held_values", Qnil);
    return Qnil;
}
static VALUE after_catch(VALUE self, VALUE source, VALUE leave) {
    (void)self;
    work_t work = { source, Qnil, Qnil, RTEST(leave) };
    rb_catch("held_values", catch_body, (VALUE)&work);
    churn(source);
    return work.made;
}
void Init_held_values(void) {
    VALUE box = rb_define_class("HeldBox", rb_cObject);
    rb_define_alloc_func(box, box_alloc);
    rb_define_method(box, "put", box_put, 1);
    rb_define_method(box, "get", box_get, 0);
    VALUE mod = rb_define_module("HeldValues");
    rb_define_module_function(mod, "after_protect", after_protect, 1);
    rb_define_module_function(mod, "after_ensure", after_ensure, 1);
    rb_define_module_function(mod, "after_raise", after_raise, 1);
    rb_define_module_function(mod, "after_catch", after_catch, 2);
}
