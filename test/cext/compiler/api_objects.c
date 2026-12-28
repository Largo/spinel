/* The functions of lib/sp_cext_api.c on objects, classes, methods, procs and
 * data objects, one method each. */
#include <ruby.h>
#include <ruby/encoding.h>

#define ONE(name) static VALUE t_##name(VALUE self, VALUE a) { return rb_##name(a); }
#define TWO(name) static VALUE t_##name(VALUE self, VALUE a, VALUE b) { return rb_##name(a, b); }
#define DEF(name, n) rb_define_module_function(m, #name, t_##name, n)

ONE(obj_dup) ONE(obj_clone) ONE(obj_instance_variables) ONE(inspect) ONE(hash) ONE(class_superclass) ONE(class_path) ONE(class_name)
ONE(mod_ancestors) ONE(mod_name) ONE(path_to_class) ONE(obj_is_proc) ONE(to_symbol) ONE(sym2str) ONE(yield_splat)
TWO(obj_is_instance_of) TWO(obj_method) TWO(obj_init_copy) TWO(proc_call)

static VALUE t_obj_id(VALUE self, VALUE a) { return rb_equal(rb_obj_id(a), rb_funcall(a, rb_intern("object_id"), 0)); }
static VALUE t_any_to_s(VALUE self, VALUE a) { return rb_any_to_s(a); }
static VALUE t_check_frozen(VALUE self, VALUE a) { rb_check_frozen(a); return Qtrue; }
static VALUE t_error_frozen_object(VALUE self, VALUE a) { rb_error_frozen_object(a); return Qnil; }
static VALUE t_error_frozen(VALUE self) { rb_error_frozen("thing"); return Qnil; }
static VALUE t_check_arity(VALUE self, VALUE n, VALUE min, VALUE max) { rb_check_arity(NUM2INT(n), NUM2INT(min), NUM2INT(max)); return Qtrue; }

static VALUE t_to_id(VALUE self, VALUE a) { return rb_id2sym(rb_to_id(a)); }
static VALUE t_id2str(VALUE self, VALUE a) { return rb_id2str(rb_sym2id(a)); }
static VALUE t_intern_str(VALUE self, VALUE a) { return ID2SYM(rb_intern_str(a)); }
static VALUE t_check_id(VALUE self, VALUE a) { ID id = rb_check_id(&a); return id ? ID2SYM(id) : Qfalse; }
static VALUE t_check_symbol_cstr(VALUE self, VALUE a) { return rb_check_symbol_cstr(RSTRING_PTR(a), RSTRING_LEN(a), rb_enc_get(a)); }

static VALUE t_check_funcall(VALUE self, VALUE v, VALUE name, VALUE arg) {
    VALUE r = rb_check_funcall(v, SYM2ID(name), 1, &arg);
    return r == Qundef ? ID2SYM(rb_intern("undefined")) : r;
}
static VALUE t_funcallv_public(VALUE self, VALUE v) { return rb_funcallv_public(v, rb_intern("hidden"), 0, NULL); }
static VALUE t_funcallv_private(VALUE self, VALUE v) { return rb_funcallv(v, rb_intern("hidden"), 0, NULL); }
static VALUE t_funcall_with_block(VALUE self, VALUE v, VALUE proc) { return rb_funcall_with_block(v, rb_intern("map"), 0, NULL, proc); }
static VALUE t_funcall_passing_block(VALUE self, VALUE v) { return rb_funcall_passing_block(v, rb_intern("select"), 0, NULL); }
static VALUE t_funcallv_kw(VALUE self, VALUE v, VALUE x, VALUE keys, VALUE kw) {
    const VALUE args[] = { x, keys };
    return rb_funcallv_kw(v, rb_intern("take"), 2, args, RTEST(kw) ? RB_PASS_KEYWORDS : RB_NO_KEYWORDS);
}
static VALUE t_method_boundp(VALUE self, VALUE k, VALUE name) {
    ID id = SYM2ID(name);
    return rb_ary_new_from_args(2, rb_method_boundp(k, id, 0) ? Qtrue : Qfalse, rb_method_boundp(k, id, 1) ? Qtrue : Qfalse);
}
static VALUE t_arity(VALUE self, VALUE obj, VALUE name) {
    return INT2FIX(rb_obj_method_arity(obj, SYM2ID(name)));
}
/* new, as a class with an allocator of its own does it */
static VALUE t_call_init_kw(VALUE self, VALUE klass, VALUE args, VALUE kw) {
    VALUE v = rb_obj_alloc(klass);
    rb_obj_call_init_kw(v, (int)RARRAY_LEN(args), RARRAY_CONST_PTR(args), RTEST(kw) ? RB_PASS_KEYWORDS : RB_NO_KEYWORDS);
    return v;
}
static VALUE t_yield_block(VALUE self, VALUE v, VALUE name, VALUE args) {
    return rb_block_call(v, rb_sym2id(name), (int)RARRAY_LEN(args), RARRAY_CONST_PTR(args), rb_yield_block, Qfalse);
}
static VALUE t_call_init(VALUE self, VALUE klass, VALUE args) {
    VALUE v = rb_obj_alloc(klass);
    rb_obj_call_init(v, (int)RARRAY_LEN(args), RARRAY_CONST_PTR(args));
    return v;
}
static VALUE t_need_block(VALUE self) { rb_need_block(); return rb_yield(INT2FIX(5)); }

static VALUE twice(RB_BLOCK_CALL_FUNC_ARGLIST(x, data)) { return rb_ary_new_from_args(3, x, data, INT2FIX(argc)); }
static VALUE t_proc_new(VALUE self, VALUE data) { return rb_proc_new(twice, data); }
static VALUE t_proc_call_kw(VALUE self, VALUE proc, VALUE args) { return rb_proc_call_kw(proc, args, RB_PASS_KEYWORDS); }
static VALUE t_proc_call_with_block(VALUE self, VALUE proc, VALUE x, VALUE block) { return rb_proc_call_with_block(proc, 1, &x, block); }

static VALUE given(VALUE v) { return v == Qundef ? ID2SYM(rb_intern("undef")) : v; }
/* scan(options, ...): two required keywords and two optional, with or without the rest */
static VALUE t_get_kwargs(VALUE self, VALUE hash, VALUE rest) {
    ID table[4] = { rb_intern("a"), rb_intern("b"), rb_intern("c"), rb_intern("d") };
    VALUE v[4];
    int n = rb_get_kwargs(hash, table, 2, RTEST(rest) ? -3 : 2, v);
    return rb_ary_new_from_args(6, INT2FIX(n), given(v[0]), given(v[1]), given(v[2]), given(v[3]), hash);
}
/* m(a, x: nil, y: nil) of a Hash that stands last: rb_get_kwargs empties its own copy */
static VALUE t_scan_kwargs(int argc, VALUE *argv, VALUE self) {
    ID table[2] = { rb_intern("x"), rb_intern("y") };
    VALUE a, options, v[2] = { Qundef, Qundef };
    rb_scan_args_kw(RB_SCAN_ARGS_LAST_HASH_KEYWORDS, argc, argv, "1:", &a, &options);
    if (!NIL_P(options)) rb_get_kwargs(options, table, 0, 2, v);
    return rb_ary_new_from_args(3, a, given(v[0]), given(v[1]));
}
static VALUE t_extract_keywords(VALUE self, VALUE hash) {
    VALUE rest = hash, keys = rb_extract_keywords(&rest);
    return rb_ary_new_from_args(2, keys ? keys : Qfalse, rest ? rest : Qfalse);
}

static VALUE t_const_defined(VALUE self, VALUE k, VALUE name) { return rb_const_defined(k, SYM2ID(name)) ? Qtrue : Qfalse; }

static int each_ivar(ID id, VALUE value, st_data_t list) {
    rb_ary_push((VALUE)list, rb_assoc_new(ID2SYM(id), value));
    return RARRAY_LEN((VALUE)list) < 2 ? ST_CONTINUE : ST_STOP;
}
static VALUE t_ivar_foreach(VALUE self, VALUE obj) {
    VALUE list = rb_ary_new();
    rb_ivar_foreach(obj, each_ivar, (st_data_t)list);
    return rb_ary_new_from_args(2, list, LONG2NUM((long)rb_ivar_count(obj)));
}

/* an untyped data object, and a typed one with a parent type */
struct counter { int n; };
static VALUE cCounter, cZeroed, cTyped;
static VALUE counter_new(VALUE klass, VALUE n) {
    struct counter *c = ALLOC(struct counter);
    c->n = NUM2INT(n);
    return Data_Wrap_Struct(klass, 0, -1, c);
}
static VALUE counter_next(VALUE self) {
    struct counter *c;
    Data_Get_Struct(self, struct counter, c);
    return INT2FIX(++c->n);
}
static VALUE zeroed_new(VALUE klass) {
    struct counter *c;
    return Data_Make_Struct(klass, struct counter, 0, -1, c);
}
static const rb_data_type_t base_type = { "base", { 0, RUBY_DEFAULT_FREE, 0 }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static const rb_data_type_t sub_type = { "sub", { 0, RUBY_DEFAULT_FREE, 0 }, &base_type, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static const rb_data_type_t other_type = { "other", { 0, RUBY_DEFAULT_FREE, 0 }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static VALUE typed_new(VALUE klass) { return TypedData_Wrap_Struct(klass, &sub_type, ALLOC(struct counter)); }
static VALUE t_kinds(VALUE self, VALUE v) {
    return rb_ary_new_from_args(3, rb_typeddata_is_kind_of(v, &base_type) ? Qtrue : Qfalse, rb_typeddata_is_kind_of(v, &sub_type) ? Qtrue : Qfalse,
                                rb_typeddata_is_kind_of(v, &other_type) ? Qtrue : Qfalse);
}
static VALUE t_get_other(VALUE self, VALUE v) { return rb_check_typeddata(v, &other_type) ? Qtrue : Qfalse; }

void Init_api_objects(void) {
    VALUE m = rb_define_module("ApiObjects");
    DEF(obj_dup, 1); DEF(obj_clone, 1); DEF(obj_instance_variables, 1); DEF(inspect, 1); DEF(hash, 1); DEF(class_superclass, 1); DEF(class_path, 1);
    DEF(class_name, 1); DEF(mod_ancestors, 1); DEF(mod_name, 1); DEF(path_to_class, 1); DEF(obj_is_proc, 1); DEF(to_symbol, 1); DEF(sym2str, 1);
    DEF(yield_splat, 1); DEF(obj_is_instance_of, 2); DEF(obj_method, 2); DEF(obj_init_copy, 2); DEF(proc_call, 2);
    DEF(obj_id, 1); DEF(any_to_s, 1); DEF(check_frozen, 1); DEF(error_frozen_object, 1); DEF(error_frozen, 0); DEF(check_arity, 3);
    DEF(to_id, 1); DEF(id2str, 1); DEF(intern_str, 1); DEF(check_id, 1); DEF(check_symbol_cstr, 1);
    DEF(check_funcall, 3); DEF(funcallv_public, 1); DEF(funcallv_private, 1); DEF(funcall_with_block, 2); DEF(funcall_passing_block, 1); DEF(funcallv_kw, 4);
    DEF(method_boundp, 2); DEF(arity, 2); DEF(need_block, 0); DEF(call_init, 2); DEF(call_init_kw, 3); DEF(yield_block, 3);
    DEF(proc_new, 1); DEF(proc_call_kw, 2); DEF(proc_call_with_block, 3); DEF(get_kwargs, 2); DEF(scan_kwargs, -1); DEF(extract_keywords, 1);
    DEF(const_defined, 2); DEF(ivar_foreach, 1); DEF(kinds, 1); DEF(get_other, 1);
    cCounter = rb_define_class_under(m, "Counter", rb_cObject);
    rb_undef_alloc_func(cCounter);
    rb_define_singleton_method(cCounter, "new", counter_new, 1);
    rb_define_method(cCounter, "next", counter_next, 0);
    cZeroed = rb_define_class_under(m, "Zeroed", rb_cObject);
    rb_undef_alloc_func(cZeroed);
    rb_define_singleton_method(cZeroed, "new", zeroed_new, 0);
    rb_define_method(cZeroed, "next", counter_next, 0);
    cTyped = rb_define_class_under(m, "Typed", rb_cObject);
    rb_undef_alloc_func(cTyped);
    rb_define_singleton_method(cTyped, "new", typed_new, 0);
}
