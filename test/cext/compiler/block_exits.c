#include <ruby.h>

/* Methods that yield to a block which leaves by break, throw or return: the
 * C frame is abandoned, so whatever the call took (its values, the block it
 * was given) has to be given back where the jump lands. */
static long made, freed;
static void item_free(void *data) { freed++; xfree(data); }
static const rb_data_type_t item_type = {
    "block_exits_item",
    { NULL, item_free, NULL, },
    0, 0, RUBY_TYPED_FREE_IMMEDIATELY,
};
static VALUE Item;

static VALUE once(VALUE self, VALUE a) { (void)self; return rb_yield(a); }
static VALUE twice(VALUE self, VALUE a, VALUE b) {
    (void)self;
    VALUE x = rb_yield(a);
    VALUE y = rb_yield(b);
    return rb_ary_new_from_args(2, x, y);
}
static VALUE once_v(int argc, VALUE *argv, VALUE self) { (void)self; return rb_yield(argc > 0 ? argv[0] : Qnil); }
static VALUE twice_v(int argc, VALUE *argv, VALUE self) {
    (void)self; (void)argc;
    VALUE x = rb_yield(argv[0]);
    VALUE y = rb_yield(argv[1]);
    return rb_ary_new_from_args(2, x, y);
}
static VALUE given(VALUE self) { (void)self; return rb_block_given_p() ? Qtrue : Qfalse; }
static VALUE given_after(VALUE self, VALUE a) { (void)self; rb_yield(a); return rb_block_given_p() ? Qtrue : Qfalse; }
static VALUE run(VALUE self, VALUE receiver) { (void)self; return rb_funcall(receiver, rb_intern("run"), 0); }
/* each object is one the call alone holds */
static VALUE each_item(VALUE self, VALUE count) {
    (void)self;
    for (long i = 0; i < FIX2LONG(count); i++) {
        long *data;
        VALUE item = TypedData_Make_Struct(Item, long, &item_type, data);
        *data = i; made++;
        rb_yield(item);
    }
    return count;
}
/* of the items made since the last call: a few may still be seen from a stale
 * stack slot, most are gone */
static VALUE mostly_freed(VALUE self) {
    (void)self;
    VALUE result = freed * 2 > made ? Qtrue : Qfalse;
    made = freed = 0;
    return result;
}
void Init_block_exits(void) {
    VALUE mod = rb_define_module("CextExits");
    Item = rb_define_class_under(mod, "Item", rb_cObject);
    rb_undef_alloc_func(Item);
    rb_define_module_function(mod, "once", once, 1);
    rb_define_module_function(mod, "twice", twice, 2);
    rb_define_module_function(mod, "once_v", once_v, -1);
    rb_define_module_function(mod, "twice_v", twice_v, -1);
    rb_define_module_function(mod, "given", given, 0);
    rb_define_module_function(mod, "given_after", given_after, 1);
    rb_define_module_function(mod, "run", run, 1);
    rb_define_module_function(mod, "each_item", each_item, 1);
    rb_define_module_function(mod, "mostly_freed", mostly_freed, 0);
}
