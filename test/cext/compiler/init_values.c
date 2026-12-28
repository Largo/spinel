/* What an Init_* makes for itself besides classes and methods: tables, frozen
 * names, encodings, instances, globals and definitions in singleton classes. */
#include <ruby.h>
#include <ruby/encoding.h>
#include <ruby/st.h>

static VALUE names, table, prefix, instance, limit, half;
static ID id_size;
static rb_encoding *utf8;
static int binary;
static unsigned long long seed;
static int kinds[3];
static st_index_t hash;

static VALUE fill(VALUE into) {
    rb_ary_push(into, rb_str_new_cstr("filled"));
    return into;
}
static VALUE done(VALUE into) {
    return rb_ary_push(into, Qtrue);
}
static VALUE never(VALUE into, VALUE error) {
    (void)error;
    return rb_ary_push(into, Qfalse);
}
static VALUE all(VALUE self) {
    return rb_ary_new_from_args(8, names, table, prefix, rb_obj_class(instance), limit, half,
                                rb_enc_from_encoding(utf8), INT2FIX(binary == rb_ascii8bit_encindex()));
}
/* what Init asked a number and a type of: the seed fits its mask and is another one each time */
static VALUE asked(VALUE self) {
    return rb_ary_new_from_args(4, seed > 0 && seed <= 0xffffffffffULL ? Qtrue : Qfalse, INT2FIX(kinds[0] == T_MODULE),
                                INT2FIX(kinds[1] == T_CLASS && kinds[2] == T_CLASS), hash == rb_memhash("key", 3) ? Qtrue : Qfalse);
}
static VALUE label(VALUE self, VALUE key) {
    return rb_hash_aref(table, key);
}
static VALUE made(VALUE self) {
    return rb_str_new_cstr("made");
}
static VALUE hidden(VALUE self) {
    return rb_str_new_cstr("hidden");
}
static VALUE through(VALUE self) {
    return rb_funcall(self, rb_intern("hidden"), 0);
}
static VALUE verbose(VALUE self) {
    VALUE before = rb_gv_get("$init_values"), now = rb_gv_set("$init_values", INT2FIX(12));
    return rb_ary_new_from_args(3, before, now, rb_gv_get("init_values"));
}
static VALUE pair(VALUE self) {
    VALUE args[2] = {INT2FIX(1), INT2FIX(2)};
    return rb_class_new_instance(2, args, rb_path2class("InitValues::Pair"));
}
static VALUE pair_sum(VALUE self) {
    return rb_funcall(rb_iv_get(self, "@a"), rb_intern("+"), 1, rb_iv_get(self, "@b"));
}
static VALUE pair_init(VALUE self, VALUE a, VALUE b) {
    rb_iv_set(self, "@a", a);
    rb_iv_set(self, "@b", b);
    return self;
}

void Init_init_values(void) {
    VALUE module = rb_define_module("InitValues"), klass, own;
    int state = 1;

    rb_require("stringio");
    id_size = rb_intern("size");
    utf8 = rb_utf8_encoding();
    binary = rb_enc_find_index("ASCII-8BIT");

    names = rb_ary_new();
    rb_gc_register_address(&names);
    rb_ary_push(names, rb_obj_freeze(rb_str_new_cstr("one")));
    rb_ary_push(names, ID2SYM(id_size));
    rb_protect(fill, names, &state);
    if (state) rb_raise(rb_eRuntimeError, "protect");
    rb_ensure(fill, names, done, names);
    rb_rescue2(fill, names, never, names, rb_eStandardError, (VALUE)0);
    rb_obj_freeze(names);

    table = rb_hash_new();
    rb_gc_register_address(&table);
    rb_hash_aset(table, ID2SYM(rb_intern("a")), INT2FIX(1));
    rb_hash_aset(table, rb_str_new_cstr("b"), rb_float_new(2.5));
    rb_hash_aset(table, rb_cString, rb_eArgError);

    prefix = rb_obj_freeze(rb_enc_str_new("pr\xC3\xA9", 4, utf8));
    rb_gc_register_mark_object(prefix);
    limit = ULL2NUM(~0ULL);
    rb_gc_register_mark_object(limit);
    half = DBL2NUM(0.5);
    rb_gc_register_mark_object(half);

    rb_define_const(module, "TABLE", table);
    rb_define_const(module, "HALF", half);
    rb_define_const(module, "LIMIT", LL2NUM(-5));
    rb_define_const(module, "BEGIN", INT2FIX(1));
    rb_define_const(module, "END", INT2FIX(2));
    rb_define_const(module, "HUGE", limit);
    rb_const_set(module, rb_intern("NAMES"), names);

    klass = rb_define_class_under(module, "Thing", rb_cObject);
    instance = rb_obj_alloc(klass);
    rb_gc_register_mark_object(instance);
    rb_ivar_set(klass, rb_intern("@count"), INT2FIX(3));

    own = rb_singleton_class(klass);
    rb_define_method(own, "made", made, 0);
    rb_define_alias(own, "built", "made");
    rb_define_attr(own, "count", 1, 0);
    rb_define_private_method(own, "hidden", hidden, 0);
    rb_define_method(own, "through", through, 0);
    rb_undef_method(CLASS_OF(klass), "new");

    klass = rb_define_class_under(module, "Pair", rb_cObject);
    rb_define_method(klass, "initialize", pair_init, 2);
    rb_define_method(klass, "sum", pair_sum, 0);

    rb_define_module_function(module, "all", all, 0);
    rb_define_module_function(module, "label", label, 1);
    rb_define_module_function(module, "verbose", verbose, 0);
    rb_define_module_function(module, "pair", pair, 0);
    rb_gv_set("$init_values", INT2FIX(7));

    seed = NUM2ULL(rb_funcall(rb_funcall(rb_cRandom, rb_intern("new_seed"), 0), rb_intern("&"), 1, LL2NUM(0xffffffffffLL)));
    kinds[0] = rb_type(module);
    kinds[1] = TYPE(klass);
    kinds[2] = rb_type(rb_cHash);
    hash = rb_memhash("key", 3);
    rb_define_module_function(module, "asked", asked, 0);
}
