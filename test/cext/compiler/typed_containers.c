/* Arrays and Hashes whose elements are of one kind, which the analysis did
 * not see on their way to C: the answer of a block that C yields to, and an
 * element of an Array. C reads them and writes to them where they are. */
#include <ruby.h>

static VALUE read_all(VALUE ary) {
    VALUE all = rb_ary_new();
    rb_ary_push(all, LONG2NUM(RARRAY_LEN(ary)));
    for (long i = -1; i <= RARRAY_LEN(ary); i++) rb_ary_push(all, rb_ary_entry(ary, i));
    rb_ary_push(all, rb_ary_subseq(ary, 1, 5));
    rb_ary_push(all, rb_ary_subseq(ary, RARRAY_LEN(ary) + 1, 1));
    return all;
}
static VALUE answer(VALUE self) { return read_all(rb_yield(Qnil)); }
static VALUE inner(VALUE self, VALUE list) {
    VALUE all = rb_ary_new();
    for (long i = 0; i < RARRAY_LEN(list); i++) rb_ary_push(all, read_all(rb_ary_entry(list, i)));
    return all;
}
static VALUE change(VALUE self, VALUE item) {
    VALUE ary = rb_yield(Qnil);
    rb_ary_push(ary, item);
    rb_ary_push(ary, item);
    rb_ary_store(ary, 0, item);
    rb_ary_store(ary, -1, rb_ary_entry(ary, 1));
    VALUE last = rb_ary_pop(ary);
    return rb_ary_new_from_args(3, ary, last, LONG2NUM(RARRAY_LEN(ary)));
}
static VALUE drop(VALUE self, VALUE item) {
    VALUE ary = rb_yield(Qnil);
    return rb_ary_new_from_args(2, rb_ary_delete(ary, item), ary);
}
static VALUE push(VALUE self, VALUE item) { return rb_ary_push(rb_yield(Qnil), item); }
static VALUE pop(VALUE self) { return rb_ary_pop(rb_yield(Qnil)); }
static VALUE too_low(VALUE self) { rb_ary_store(rb_yield(Qnil), -9, Qnil); return Qnil; }
static VALUE applied(VALUE self, VALUE object) { return rb_apply(object, rb_intern("total"), rb_yield(Qnil)); }

static VALUE set(VALUE self, VALUE key, VALUE value) {
    VALUE hash = rb_yield(Qnil);
    rb_hash_aset(hash, key, value);
    return rb_ary_new_from_args(4, hash, rb_hash_aref(hash, key), LONG2NUM((long)RHASH_SIZE(hash)), rb_hash_lookup2(hash, rb_str_new_cstr("none"), Qfalse));
}
static VALUE clear(VALUE self) { return rb_hash_clear(rb_yield(Qnil)); }

void Init_typed_containers(void) {
    VALUE m = rb_define_module("CextTyped");
    rb_define_singleton_method(m, "answer", answer, 0);
    rb_define_singleton_method(m, "inner", inner, 1);
    rb_define_singleton_method(m, "change", change, 1);
    rb_define_singleton_method(m, "drop", drop, 1);
    rb_define_singleton_method(m, "push", push, 1);
    rb_define_singleton_method(m, "pop", pop, 0);
    rb_define_singleton_method(m, "too_low", too_low, 0);
    rb_define_singleton_method(m, "applied", applied, 1);
    rb_define_singleton_method(m, "set", set, 2);
    rb_define_singleton_method(m, "clear", clear, 0);
}
