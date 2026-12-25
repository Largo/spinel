/* The accessors an extension object reads in place when it is compiled for
 * the program (include/ruby/spinel_direct.h): each one on the representation
 * it reads for itself and on the ones it leaves to the bridge. */
#include <ruby.h>
#include <limits.h>
#include <string.h>

/* ---- TypedData: two types and a child of the first ---- */
struct counter { long n; };
#define COUNTER(name, parent, start) \
    static const rb_data_type_t name##_type = { \
        "inline_" #name, { NULL, RUBY_TYPED_DEFAULT_FREE, NULL, }, parent, 0, RUBY_TYPED_FREE_IMMEDIATELY, \
    }; \
    static VALUE name##_alloc(VALUE klass) { \
        struct counter *c; \
        VALUE object = TypedData_Make_Struct(klass, struct counter, &name##_type, c); \
        c->n = start; \
        return object; \
    }
COUNTER(counter, 0, 1)
COUNTER(child, &counter_type, 2)
COUNTER(other, 0, 3)
static VALUE counter_bump(VALUE self, VALUE by) {
    struct counter *c;
    TypedData_Get_Struct(self, struct counter, &counter_type, c);
    c->n += NUM2LONG(by);
    return self;
}
/* any object: the type check is what answers */
static VALUE counter_value(VALUE self, VALUE object) {
    struct counter *c;
    TypedData_Get_Struct(object, struct counter, &counter_type, c);
    return LONG2NUM(c->n);
}
static VALUE other_value(VALUE self, VALUE object) {
    struct counter *c;
    TypedData_Get_Struct(object, struct counter, &other_type, c);
    return LONG2NUM(c->n);
}
static VALUE data_facts(VALUE self, VALUE object) {
    struct counter *c = DATA_PTR(object);
    return rb_ary_new_from_args(4, LONG2NUM(c->n), DATA_PTR(object) == RTYPEDDATA_DATA(object) ? Qtrue : Qfalse,
        rb_str_new_cstr(RTYPEDDATA_TYPE(object)->wrap_struct_name),
        rb_check_typeddata(object, RTYPEDDATA_TYPE(object)) == (void *)c ? Qtrue : Qfalse);
}

/* ---- numbers ---- */
#define CONVERT(name, make, take) static VALUE name(VALUE self, VALUE v) { return make(take(v)); }
CONVERT(to_long, LONG2NUM, NUM2LONG)
CONVERT(to_int, INT2NUM, NUM2INT)
CONVERT(to_uint, UINT2NUM, NUM2UINT)
CONVERT(to_ll, LL2NUM, NUM2LL)
CONVERT(to_ulong, ULONG2NUM, NUM2ULONG)
CONVERT(to_ull, ULL2NUM, NUM2ULL)
CONVERT(to_size, SIZET2NUM, NUM2SIZET)
CONVERT(to_dbl, DBL2NUM, NUM2DBL)
/* a Fixnum decoded, and encoded again halved and negated to show the sign */
static VALUE fix(VALUE self, VALUE v) {
    return rb_ary_new_from_args(4, LONG2FIX(FIX2LONG(v)), LONG2NUM(FIX2LONG(v) / 2), LONG2NUM(-(FIX2LONG(v) / 4)),
        INT2FIX(FIX2INT(INT2FIX((int)(FIX2LONG(v) % 1000)))));
}
static VALUE limits(VALUE self) {
    const VALUE all[] = {
        LONG2NUM(LONG_MAX), LONG2NUM(LONG_MIN), LONG2NUM(RUBY_FIXNUM_MAX), LONG2NUM(RUBY_FIXNUM_MAX + 1),
        LONG2NUM(RUBY_FIXNUM_MIN), LONG2NUM(RUBY_FIXNUM_MIN - 1), INT2NUM(INT_MAX), INT2NUM(INT_MIN), UINT2NUM(UINT_MAX),
        ULONG2NUM(ULONG_MAX), ULONG2NUM((unsigned long)RUBY_FIXNUM_MAX + 1), LL2NUM(LLONG_MIN), ULL2NUM(ULLONG_MAX),
    };
    VALUE out = rb_ary_new();
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) rb_ary_push(out, all[i]);
    return out;
}
static VALUE add_dbl(VALUE self, VALUE a, VALUE b) { return rb_float_new(NUM2DBL(a) + NUM2DBL(b)); }

/* ---- Strings: the bytes and the length, and the length after C changed it ---- */
static VALUE str_stat(VALUE self, VALUE s) {
    Check_Type(s, T_STRING);
    const char *p = RSTRING_PTR(s);
    long n = RSTRING_LEN(s);
    unsigned long sum = 0;
    for (long i = 0; i < n; i++) sum = (sum * 31 + (unsigned char)p[i]) % 1000003;
    return rb_ary_new_from_args(3, LONG2NUM(n), ULONG2NUM(sum), LONG2NUM(RSTRING_END(s) - StringValuePtr(s)));
}
static VALUE str_grow(VALUE self, VALUE s) {
    long before = RSTRING_LEN(s);
    rb_str_cat(s, "\0xyz", 4);
    long grown = RSTRING_LEN(s);
    rb_str_resize(s, before + 2);
    long cut = RSTRING_LEN(s);
    return rb_ary_new_from_args(4, LONG2NUM(before), LONG2NUM(grown), LONG2NUM(cut),
        INT2FIX((unsigned char)RSTRING_PTR(s)[cut - 1]));
}
static VALUE str_made(VALUE self, VALUE count) {
    VALUE s = rb_str_new(NULL, NUM2LONG(count));
    memset(RSTRING_PTR(s), 'z', (size_t)RSTRING_LEN(s));
    return rb_ary_new_from_args(4, LONG2NUM(RSTRING_LEN(s)), s, LONG2NUM(RSTRING_LEN(rb_str_buf_new(64))),
        LONG2NUM(RSTRING_LEN(rb_str_new("a\0b", 3))));
}

/* ---- Arrays: each element, past both ends too ---- */
static VALUE ary_stat(VALUE self, VALUE a) {
    Check_Type(a, T_ARRAY);
    long n = RARRAY_LEN(a);
    VALUE out = rb_ary_new(), types = rb_ary_new();
    for (long i = -(n + 1); i <= n; i++) rb_ary_push(out, rb_ary_entry(a, i));
    for (long i = 0; i < n; i++) rb_ary_push(types, INT2FIX(rb_type(RARRAY_AREF(a, i))));
    return rb_ary_new_from_args(3, LONG2NUM(n), out, types);
}
static VALUE ary_sum(VALUE self, VALUE a) {
    long sum = 0;
    for (long i = 0; i < RARRAY_LEN(a); i++) sum += NUM2LONG(RARRAY_AREF(a, i));
    return LONG2NUM(sum);
}
/* An element C took out of the Array is C's for the rest of the call: the
 * Array no longer holds it, and what C allocates next must not take it. */
static VALUE ary_held(VALUE self, VALUE a) {
    VALUE first = rb_ary_entry(a, 0), second = RARRAY_AREF(a, 1);
    rb_ary_store(a, 0, Qnil);
    rb_ary_store(a, 1, Qnil);
    rb_gc_start();
    VALUE filler = rb_ary_new();
    for (int i = 0; i < 64; i++) rb_ary_push(filler, rb_str_new_cstr("something else in its place"));
    return rb_ary_new_from_args(3, first, second, LONG2NUM(RARRAY_LEN(filler)));
}

/* ---- types and classes ---- */
static const int types[] = {T_FIXNUM, T_BIGNUM, T_FLOAT, T_STRING, T_ARRAY, T_HASH, T_SYMBOL, T_NIL, T_TRUE,
                            T_FALSE, T_OBJECT, T_DATA, T_CLASS, T_MODULE};
/* the type, and which of the types RB_TYPE_P says it is */
static VALUE type_of(VALUE self, VALUE v) {
    char flags[sizeof types / sizeof *types + 1] = {0};
    for (size_t i = 0; i < sizeof types / sizeof *types; i++) flags[i] = RB_TYPE_P(v, types[i]) ? '1' : '0';
    if ((int)TYPE(v) != (int)rb_type(v)) rb_raise(rb_eRuntimeError, "TYPE and rb_type differ");
    return rb_ary_new_from_args(2, INT2FIX(rb_type(v)), rb_str_new_cstr(flags));
}
static VALUE check(VALUE self, VALUE v, VALUE type) { Check_Type(v, FIX2INT(type)); return Qtrue; }
static VALUE class_of(VALUE self, VALUE v) {
    VALUE klass = rb_obj_class(v);
    return rb_ary_new_from_args(6, klass, klass == CLASS_OF(v) ? Qtrue : Qfalse, klass == rb_class_of(v) ? Qtrue : Qfalse,
        klass == rb_cInteger ? Qtrue : Qfalse, klass == rb_cFloat ? Qtrue : Qfalse, klass == rb_cSymbol ? Qtrue : Qfalse);
}

void Init_inline_accessors(void) {
    VALUE mod = rb_define_module("CextInline");
    VALUE counter = rb_define_class_under(mod, "Counter", rb_cObject);
    rb_define_alloc_func(counter, counter_alloc);
    rb_define_method(counter, "bump", counter_bump, 1);
    VALUE child = rb_define_class_under(mod, "Child", counter);
    rb_define_alloc_func(child, child_alloc);
    VALUE other = rb_define_class_under(mod, "Other", rb_cObject);
    rb_define_alloc_func(other, other_alloc);
#define FUNCTION(name, arity) rb_define_module_function(mod, #name, name, arity)
    FUNCTION(counter_value, 1); FUNCTION(other_value, 1); FUNCTION(data_facts, 1);
    FUNCTION(to_long, 1); FUNCTION(to_int, 1); FUNCTION(to_uint, 1); FUNCTION(to_ll, 1);
    FUNCTION(to_ulong, 1); FUNCTION(to_ull, 1); FUNCTION(to_size, 1); FUNCTION(to_dbl, 1);
    FUNCTION(fix, 1); FUNCTION(limits, 0); FUNCTION(add_dbl, 2);
    FUNCTION(str_stat, 1); FUNCTION(str_grow, 1); FUNCTION(str_made, 1);
    FUNCTION(ary_stat, 1); FUNCTION(ary_sum, 1); FUNCTION(ary_held, 1);
    FUNCTION(type_of, 1); FUNCTION(check, 2); FUNCTION(class_of, 1);
}
