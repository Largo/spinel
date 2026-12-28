/* The Array, Hash, Range and Struct functions of lib/sp_cext_api.c, one method each. */
#include <ruby.h>

#define ONE(name) static VALUE t_##name(VALUE self, VALUE a) { return rb_##name(a); }
#define TWO(name) static VALUE t_##name(VALUE self, VALUE a, VALUE b) { return rb_##name(a, b); }
#define DEF(name, n) rb_define_module_function(m, #name, t_##name, n)

TWO(assoc_new) TWO(ary_concat) TWO(ary_plus) TWO(ary_includes) TWO(ary_join) TWO(ary_unshift) TWO(ary_replace)
ONE(ary_clear) ONE(ary_dup) ONE(ary_each) ONE(ary_freeze) ONE(ary_reverse) ONE(ary_shift) ONE(ary_sort) ONE(ary_sort_bang)
ONE(ary_to_ary) ONE(ary_to_s) ONE(check_array_type) ONE(check_hash_type) ONE(Array) ONE(Hash)
TWO(hash_delete) TWO(hash_fetch) TWO(hash_set_ifnone)
ONE(hash_delete_if) ONE(hash_size)
ONE(struct_size) TWO(struct_aref)

static VALUE t_ary_cat(VALUE self, VALUE a) {
    const VALUE more[] = { INT2FIX(1), Qnil, ID2SYM(rb_intern("x")) };
    return rb_ary_cat(a, more, 3);
}
static VALUE t_ary_delete_at(VALUE self, VALUE a, VALUE i) { return rb_ary_delete_at(a, NUM2LONG(i)); }
static VALUE t_ary_resize(VALUE self, VALUE a, VALUE n) { return rb_ary_resize(a, NUM2LONG(n)); }
static VALUE t_ary_ptr(VALUE self, VALUE a) {
    VALUE out = rb_ary_new();
    const VALUE *p = RARRAY_CONST_PTR(a);
    for (long i = RARRAY_LEN(a); i-- > 0;) rb_ary_push(out, p[i]);
    return out;
}
/* the macro in the loop; and once more after Ruby code that may change the Array */
static VALUE t_ary_ptr_again(VALUE self, VALUE a) {
    long sum = 0;
    for (long i = 0; i < RARRAY_LEN(a); i++) sum += NUM2LONG(RARRAY_PTR(a)[i]) - NUM2LONG(RARRAY_CONST_PTR(a)[0]);
    VALUE first = RARRAY_PTR(a)[0];
    rb_yield(a);
    rb_ary_push(a, first);
    return rb_ary_new_from_args(3, LONG2NUM(sum), RARRAY_PTR(a)[0], RARRAY_PTR(a)[RARRAY_LEN(a) - 1]);
}

static VALUE t_hash_size_num(VALUE self, VALUE h) { return SIZET2NUM(rb_hash_size_num(h)); }
static VALUE both(VALUE key, VALUE a, VALUE b) { return rb_ary_new_from_args(3, key, a, b); }
static VALUE t_hash_update_by(VALUE self, VALUE a, VALUE b) { return rb_hash_update_by(a, b, both); }
static VALUE t_hash_update(VALUE self, VALUE a, VALUE b) { return rb_hash_update_by(a, b, NULL); }
static VALUE t_hash_bulk_insert(VALUE self, VALUE h) {
    const VALUE items[] = { INT2FIX(1), Qtrue, INT2FIX(2), Qfalse, INT2FIX(1), Qnil };
    rb_hash_bulk_insert(6, items, h);
    return h;
}
static int drop_even(VALUE key, VALUE value, VALUE seen) {
    rb_ary_push(seen, key);
    return FIXNUM_P(value) && FIX2LONG(value) % 2 == 0 ? ST_DELETE : ST_CONTINUE;
}
static VALUE t_hash_foreach_delete(VALUE self, VALUE h) {
    VALUE seen = rb_ary_new();
    rb_hash_foreach(h, drop_even, seen);
    return rb_assoc_new(h, seen);
}
/* a callback that takes keys out itself: the one it is given, an earlier one, a later one, all; or puts one in */
struct changes { VALUE hash, seen; int way; };
static int change(VALUE key, VALUE value, VALUE data) {
    struct changes *c = (struct changes *)data;
    rb_ary_push(c->seen, value);
    switch (c->way) {
    case 0: rb_hash_delete(c->hash, key); break;
    case 1: if (value == INT2FIX(3)) rb_hash_delete(c->hash, INT2FIX(1)); break;
    case 2: if (value == INT2FIX(2)) rb_hash_delete(c->hash, INT2FIX(4)); break;
    case 3: rb_hash_clear(c->hash); break;
    case 4: rb_funcall(c->hash, rb_intern("delete"), 1, key); return ST_DELETE;
    case 5: rb_hash_aset(c->hash, INT2FIX(9), key); break;
    default: rb_yield(value);
    }
    return ST_CONTINUE;
}
static VALUE t_hash_foreach_change(VALUE self, VALUE h, VALUE way) {
    struct changes c = {h, rb_ary_new(), NUM2INT(way)};
    rb_hash_foreach(h, change, (VALUE)&c);
    return rb_assoc_new(h, c.seen);
}

static VALUE t_range_new(VALUE self, VALUE a, VALUE b, VALUE excl) { return rb_range_new(a, b, RTEST(excl)); }
static VALUE t_range_values(VALUE self, VALUE r) {
    VALUE beg, end;
    int excl;
    if (!rb_range_values(r, &beg, &end, &excl)) return Qfalse;
    return rb_ary_new_from_args(3, beg, end, excl ? Qtrue : Qfalse);
}
static VALUE t_range_beg_len(VALUE self, VALUE r, VALUE n, VALUE err) {
    long beg = -99, len = -99;
    VALUE known = rb_range_beg_len(r, &beg, &len, NUM2LONG(n), NUM2INT(err));
    return RTEST(known) ? rb_ary_new_from_args(2, LONG2NUM(beg), LONG2NUM(len)) : known;
}

/* the lists are hidden objects in CRuby */
static VALUE t_struct_members(VALUE self, VALUE s) { return rb_ary_dup(rb_struct_members(s)); }
static VALUE t_struct_s_members(VALUE self, VALUE k) { return rb_ary_dup(rb_struct_s_members(k)); }
static VALUE t_struct_aset(VALUE self, VALUE s, VALUE i, VALUE v) { return rb_struct_aset(s, i, v); }
static VALUE t_struct_getmember(VALUE self, VALUE s, VALUE name) { return rb_struct_getmember(s, SYM2ID(name)); }

void Init_api_lists(void) {
    VALUE m = rb_define_module("ApiLists");
    DEF(assoc_new, 2); DEF(ary_concat, 2); DEF(ary_plus, 2); DEF(ary_includes, 2); DEF(ary_join, 2); DEF(ary_unshift, 2); DEF(ary_replace, 2);
    DEF(ary_clear, 1); DEF(ary_dup, 1); DEF(ary_each, 1); DEF(ary_freeze, 1); DEF(ary_reverse, 1); DEF(ary_shift, 1); DEF(ary_sort, 1);
    DEF(ary_sort_bang, 1); DEF(ary_to_ary, 1); DEF(ary_to_s, 1); DEF(check_array_type, 1); DEF(check_hash_type, 1); DEF(Array, 1); DEF(Hash, 1);
    DEF(hash_delete, 2); DEF(hash_fetch, 2); DEF(hash_set_ifnone, 2); DEF(hash_delete_if, 1);
    DEF(hash_size, 1); DEF(struct_members, 1); DEF(struct_size, 1); DEF(struct_s_members, 1); DEF(struct_aref, 2);
    DEF(ary_cat, 1); DEF(ary_delete_at, 2); DEF(ary_resize, 2); DEF(ary_ptr, 1); DEF(ary_ptr_again, 1);
    DEF(hash_size_num, 1); DEF(hash_update_by, 2); DEF(hash_update, 2); DEF(hash_bulk_insert, 1); DEF(hash_foreach_delete, 1);
    DEF(hash_foreach_change, 2);
    DEF(range_new, 3); DEF(range_values, 1); DEF(range_beg_len, 3); DEF(struct_aset, 3); DEF(struct_getmember, 2);
}
