/* RARRAY_PTR of an extension that writes through it: what C writes is in the Array for the next that reads it,
 * whichever way it is read, and what Ruby changed is there when C asks again. */
#include <ruby.h>

static VALUE fill(VALUE self, VALUE a, VALUE x) {
    VALUE *p = RARRAY_PTR(a);
    for (long i = 0; i < RARRAY_LEN(a); i++) p[i] = x;
    return a;
}
static void swap(VALUE *a, VALUE *b) { VALUE t = *a; *a = *b; *b = t; }
static VALUE reverse(VALUE self, VALUE a) {
    VALUE *p = RARRAY_PTR(a), *q = p + RARRAY_LEN(a);
    while (p < q) swap(p++, --q);
    return Qnil;
}
static void put_first(VALUE *p, long at) { for (; at > 0; at--) swap(&p[at], &p[at - 1]); }
static VALUE rotate(VALUE self, VALUE a) {
    put_first(RARRAY_PTR(a), RARRAY_LEN(a) - 1);
    return a;
}
static VALUE squares(VALUE self, VALUE n) {
    VALUE a = rb_ary_new_capa(NUM2LONG(n));
    if (NUM2LONG(n)) rb_ary_store(a, NUM2LONG(n) - 1, Qnil);
    VALUE *p = RARRAY_PTR(a);
    for (long i = 0; i < NUM2LONG(n); i++) p[i] = i % 2 ? rb_sprintf("%ld", i * i) : DBL2NUM(i * 1e300);
    return a;
}
/* the macro in the loop */
static VALUE twice(VALUE self, VALUE a) {
    for (long i = 0; i < RARRAY_LEN(a); i++) RARRAY_PTR(a)[i] = LONG2NUM(NUM2LONG(RARRAY_PTR(a)[i]) * 2);
    return a;
}
/* more Arrays than one in a call */
static VALUE first_of_each(VALUE self, VALUE rows, VALUE x) {
    for (long i = 0; i < RARRAY_LEN(rows); i++) RARRAY_PTR(rb_ary_entry(rows, i))[0] = x;
    VALUE seen = rb_ary_new();
    for (long i = 0; i < RARRAY_LEN(rows); i++) rb_ary_push(seen, RARRAY_PTR(RARRAY_PTR(rows)[i])[0]);
    return seen;
}
/* the functions that read or change the Array themselves */
static VALUE entries(VALUE self, VALUE a, VALUE h) {
    VALUE out = rb_ary_new();
    VALUE *p = RARRAY_PTR(a);
    p[0] = INT2FIX(10); p[1] = rb_str_new_cstr("ten"); p[RARRAY_LEN(a) - 1] = Qtrue;
    rb_ary_push(out, rb_ary_entry(a, 0)); rb_ary_push(out, RARRAY_AREF(a, 1)); rb_ary_push(out, rb_ary_entry(a, -1));
    rb_ary_push(out, RARRAY_CONST_PTR(a)[1]);
    p[2] = INT2FIX(11);
    rb_ary_push(out, rb_ary_subseq(a, 1, 2));
    rb_ary_store(a, 0, ID2SYM(rb_intern("stored")));
    rb_ary_push(out, RARRAY_PTR(a)[0]);
    RARRAY_PTR(a)[0] = INT2FIX(12);
    rb_ary_push(a, Qnil);
    p = RARRAY_PTR(a);
    p[RARRAY_LEN(a) - 1] = INT2FIX(13);
    rb_ary_push(out, rb_ary_pop(a));
    rb_ary_push(a, INT2FIX(14));
    rb_ary_push(out, RARRAY_PTR(a)[RARRAY_LEN(a) - 1]);
    RARRAY_PTR(a)[1] = INT2FIX(15);
    rb_ary_push(out, rb_ary_delete(a, INT2FIX(15)));
    rb_ary_push(out, RARRAY_PTR(a)[1]);
    RARRAY_PTR(a)[0] = INT2FIX(1);
    rb_ary_push(out, rb_hash_aref(h, a)); rb_ary_push(out, rb_hash_lookup(h, a));
    RARRAY_PTR(a)[0] = INT2FIX(2);
    rb_ary_push(out, rb_sprintf("%" PRIsVALUE, a));
    RARRAY_PTR(a)[0] = INT2FIX(3);
    rb_ary_push(out, rb_ary_dup(a));
    RARRAY_PTR(a)[0] = INT2FIX(4);
    rb_obj_freeze(a);
    return out;
}
/* Ruby code that reads and changes the Array between */
static VALUE between(VALUE self, VALUE a) {
    VALUE out = rb_ary_new();
    VALUE *p = RARRAY_PTR(a);
    p[0] = INT2FIX(1);
    rb_ary_push(out, rb_inspect(a));
    p[1] = INT2FIX(2);
    rb_yield(a);
    p[0] = INT2FIX(3);
    rb_ary_push(out, RARRAY_PTR(a)[2]);
    rb_ary_push(out, rb_ary_entry(a, 0));
    return out;
}
static VALUE number(VALUE self, VALUE a, VALUE n) {
    RARRAY_PTR(a)[0] = INT2FIX(20);
    long i = NUM2LONG(n);
    return rb_ary_new_from_args(2, LONG2NUM(i), RARRAY_PTR(a)[0]);
}
static VALUE each(RB_BLOCK_CALL_FUNC_ARGLIST(yielded, a)) {
    RARRAY_PTR(a)[0] = rb_str_plus(RARRAY_PTR(a)[0], yielded);
    return Qnil;
}
static VALUE collect(VALUE self, VALUE a, VALUE words) {
    VALUE *p = RARRAY_PTR(a);
    p[0] = rb_str_new_cstr(">");
    rb_block_call(words, rb_intern("each"), 0, NULL, each, a);
    return RARRAY_PTR(a)[0];
}
/* an exception that leaves the call, or only a part of it */
static VALUE leave(VALUE self, VALUE a, VALUE n) {
    RARRAY_PTR(a)[0] = rb_str_new_cstr("left");
    if (NIL_P(n)) rb_raise(rb_eArgError, "on purpose");
    return LONG2NUM(NUM2LONG(n));
}
static VALUE write_and_raise(VALUE a) {
    RARRAY_PTR(a)[1] = rb_str_new_cstr("inner");
    rb_raise(rb_eArgError, "on purpose");
}
static VALUE rescued(VALUE self, VALUE a) {
    int state;
    RARRAY_PTR(a)[0] = rb_str_new_cstr("outer");
    rb_protect(write_and_raise, a, &state);
    rb_set_errinfo(Qnil);
    return rb_ary_new_from_args(2, rb_ary_entry(a, 1), RARRAY_PTR(a)[0]);
}
static VALUE text(VALUE self, VALUE a) { return rb_str_new_cstr(StringValuePtr(RARRAY_PTR(a)[0])); }
static VALUE answered(VALUE self, VALUE x) { return fill(self, rb_yield(Qnil), x); }

void Init_array_pointer(void) {
    VALUE m = rb_define_module("ArrayPointer");
    rb_define_module_function(m, "fill", fill, 2);
    rb_define_module_function(m, "reverse", reverse, 1);
    rb_define_module_function(m, "rotate", rotate, 1);
    rb_define_module_function(m, "squares", squares, 1);
    rb_define_module_function(m, "twice", twice, 1);
    rb_define_module_function(m, "first_of_each", first_of_each, 2);
    rb_define_module_function(m, "entries", entries, 2);
    rb_define_module_function(m, "between", between, 1);
    rb_define_module_function(m, "number", number, 2);
    rb_define_module_function(m, "collect", collect, 2);
    rb_define_module_function(m, "leave", leave, 2);
    rb_define_module_function(m, "rescued", rescued, 1);
    rb_define_module_function(m, "text", text, 1);
    rb_define_module_function(m, "answered", answered, 1);
}
