/* Every st_table function: the numeric, the string and an own type, deleting
 * and inserting while iterating, and a table that grows. */
#include <ruby.h>
#include <ruby/st.h>

static int push_pair(st_data_t key, st_data_t val, st_data_t list) {
    rb_ary_push((VALUE)list, rb_assoc_new(LONG2NUM((long)key), LONG2NUM((long)val)));
    return ST_CONTINUE;
}
static VALUE pairs(st_table *t) {
    VALUE list = rb_ary_new();
    st_foreach(t, push_pair, (st_data_t)list);
    return list;
}
static int drop_odd(st_data_t key, st_data_t val, st_data_t arg) { return key % 2 ? ST_DELETE : ST_CONTINUE; }
static int stop_at(st_data_t key, st_data_t val, st_data_t arg) {
    st_data_t *state = (st_data_t *)arg;
    state[1]++;
    return key == state[0] ? ST_STOP : ST_CONTINUE;
}
static st_table *growing;
static int grow(st_data_t key, st_data_t val, st_data_t arg) {
    if (key < 100) st_insert(growing, key + 100, val);
    return ST_CONTINUE;
}

static int clear_and_drop(st_data_t key, st_data_t val, st_data_t table) { st_clear((st_table *)table); return ST_DELETE; }
static int delete_and_drop(st_data_t key, st_data_t val, st_data_t table) { st_delete((st_table *)table, &key, 0); return ST_DELETE; }
/* a callback that takes out itself what it answers ST_DELETE for */
static VALUE dropped_twice(VALUE self) {
    st_table *t = st_init_numtable();
    VALUE out = rb_ary_new();
    for (st_data_t i = 1; i < 5; i++) st_insert(t, i, i);
    st_foreach(t, clear_and_drop, (st_data_t)t);
    rb_ary_push(out, LONG2NUM((long)t->num_entries));
    st_insert(t, 7, 8);
    rb_ary_push(out, LONG2NUM((long)t->num_entries));
    rb_ary_push(out, pairs(t));
    st_foreach(t, delete_and_drop, (st_data_t)t);
    rb_ary_push(out, LONG2NUM((long)t->num_entries));
    st_free_table(t);
    return out;
}
static VALUE numbers(VALUE self) {
    st_table *t = st_init_numtable(), *copy;
    st_data_t v = 77, k;
    VALUE out = rb_ary_new();
    rb_ary_push(out, INT2FIX(st_insert(t, 1, 10)));
    rb_ary_push(out, INT2FIX(st_insert(t, 2, 20)));
    rb_ary_push(out, INT2FIX(st_insert(t, 1, 11)));
    rb_ary_push(out, INT2FIX(st_lookup(t, 1, &v)));
    rb_ary_push(out, LONG2NUM((long)v));
    rb_ary_push(out, INT2FIX(st_lookup(t, 9, &v)));
    rb_ary_push(out, LONG2NUM((long)v));
    rb_ary_push(out, INT2FIX(st_lookup(t, 2, 0)));
    rb_ary_push(out, INT2FIX(st_is_member(t, 3)));
    st_add_direct(t, 3, 30);
    copy = st_copy(t);
    k = 2;
    rb_ary_push(out, INT2FIX(st_delete(t, &k, &v)));
    rb_ary_push(out, LONG2NUM((long)v));
    rb_ary_push(out, INT2FIX(st_delete(t, &k, 0)));
    rb_ary_push(out, pairs(t));
    rb_ary_push(out, pairs(copy));
    rb_ary_push(out, LONG2NUM((long)t->num_entries));
    st_clear(t);
    rb_ary_push(out, LONG2NUM((long)t->num_entries));
    rb_ary_push(out, INT2FIX(st_lookup(t, 1, 0)));
    st_insert(t, 5, 50);
    rb_ary_push(out, pairs(t));
    rb_ary_push(out, st_memsize(t) > 0 ? Qtrue : Qfalse);
    st_free_table(t);
    st_free_table(copy);
    return out;
}
static VALUE iterating(VALUE self) {
    st_table *t = st_init_numtable_with_size(4);
    st_data_t state[2] = { 6, 0 };
    VALUE out = rb_ary_new();
    long sum = 0;
    for (st_data_t i = 0; i < 40; i++) st_insert(t, i * 7 % 41, i);
    st_foreach(t, drop_odd, 0);
    rb_ary_push(out, pairs(t));
    st_foreach(t, stop_at, (st_data_t)state);
    rb_ary_push(out, LONG2NUM((long)state[1]));
    growing = t;
    st_foreach_safe(t, grow, 0);
    rb_ary_push(out, LONG2NUM((long)t->num_entries));
    rb_ary_push(out, pairs(t));
    for (st_data_t i = 1000; i < 6000; i++) st_insert(t, i * 8, i);
    for (st_data_t i = 1000, v; i < 6000; i++) if (st_lookup(t, i * 8, &v)) sum += (long)v;
    rb_ary_push(out, LONG2NUM(sum));
    for (st_data_t i = 1000, k; i < 5990; i++) { k = i * 8; st_delete(t, &k, 0); }
    rb_ary_push(out, LONG2NUM((long)t->num_entries));
    st_free_table(t);
    return out;
}

static int push_name(st_data_t key, st_data_t val, st_data_t list) {
    rb_ary_push((VALUE)list, rb_assoc_new(rb_str_new_cstr((const char *)key), LONG2NUM((long)val)));
    return ST_CONTINUE;
}
static VALUE strings(VALUE self) {
    st_table *t = st_init_strtable(), *sized = st_init_strtable_with_size(3);
    char other[] = "one";
    st_data_t v = 0, k = (st_data_t)other;
    VALUE out = rb_ary_new(), list = rb_ary_new();
    st_insert(t, (st_data_t)"one", 1);
    st_insert(t, (st_data_t)"two", 2);
    st_insert(sized, (st_data_t)"three", 3);
    rb_ary_push(out, INT2FIX(st_lookup(t, (st_data_t)other, &v)));
    rb_ary_push(out, LONG2NUM((long)v));
    rb_ary_push(out, INT2FIX(st_lookup(t, (st_data_t)"three", 0)));
    rb_ary_push(out, INT2FIX(st_delete(t, &k, &v)));
    rb_ary_push(out, k != (st_data_t)other ? Qtrue : Qfalse);
    st_foreach(t, push_name, (st_data_t)list);
    st_foreach(sized, push_name, (st_data_t)list);
    rb_ary_push(out, list);
    st_free_table(t);
    st_free_table(sized);
    return out;
}

static int same_tens(st_data_t a, st_data_t b) { return a / 10 != b / 10; }
static st_index_t hash_tens(st_data_t a) { return (st_index_t)(a / 10 % 2); }
static const struct st_hash_type tens = { same_tens, hash_tens };
static VALUE own_type(VALUE self) {
    st_table *t = st_init_table(&tens), *sized = st_init_table_with_size(&tens, 100);
    VALUE out = rb_ary_new();
    for (st_data_t i = 1; i < 60; i += 4) { st_insert(t, i, i); st_insert(sized, 60 - i, i); }
    rb_ary_push(out, pairs(t));
    rb_ary_push(out, pairs(sized));
    st_free_table(t);
    st_free_table(sized);
    return out;
}
static VALUE cases(VALUE self, VALUE a, VALUE b, VALUE n) {
    const char *x = StringValueCStr(a), *y = StringValueCStr(b);
    int whole = st_strcasecmp(x, y), part = st_strncasecmp(x, y, NUM2SIZET(n));
    return rb_ary_new_from_args(4, INT2FIX((whole > 0) - (whole < 0)), INT2FIX((part > 0) - (part < 0)), INT2FIX(st_numcmp(1, 2)), INT2FIX(st_numcmp(2, 2)));
}

void Init_st_tables(void) {
    VALUE m = rb_define_module("StTables");
    rb_define_module_function(m, "numbers", numbers, 0);
    rb_define_module_function(m, "iterating", iterating, 0);
    rb_define_module_function(m, "strings", strings, 0);
    rb_define_module_function(m, "dropped_twice", dropped_twice, 0);
    rb_define_module_function(m, "own_type", own_type, 0);
    rb_define_module_function(m, "cases", cases, 3);
}
