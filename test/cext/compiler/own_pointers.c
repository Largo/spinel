#include <ruby.h>

/* Pointers of C's own cast to VALUE and back, which the runtime hands on and
 * never reads: the data of rb_block_call, the result of a protected body. */
typedef struct { long sum, calls; VALUE longest; } memo_t;
static VALUE add(RB_BLOCK_CALL_FUNC_ARGLIST(yielded, data)) {
    (void)argc; (void)argv; (void)blockarg;
    memo_t *memo = (memo_t *)data;
    long length = RSTRING_LEN(yielded);
    memo->sum += length; memo->calls++;
    if (NIL_P(memo->longest) || length > RSTRING_LEN(memo->longest)) memo->longest = rb_str_plus(yielded, rb_str_new_cstr("!"));
    rb_gc_start();
    return Qnil;
}
static VALUE result(const memo_t *memo) {
    return rb_ary_new_from_args(3, LONG2FIX(memo->sum), LONG2FIX(memo->calls), memo->longest);
}
static VALUE each_into(VALUE list, memo_t *memo) {
    memo->longest = Qnil;
    rb_block_call(list, rb_intern("each"), 0, NULL, add, (VALUE)memo);
    return result(memo);
}
static VALUE on_stack(VALUE self, VALUE list) { (void)self; memo_t memo = { 0, 0, Qnil }; return each_into(list, &memo); }
static VALUE on_heap(VALUE self, VALUE list) {
    (void)self;
    memo_t *memo = ZALLOC(memo_t);
    /* no collector looks into memory of malloc */
    rb_gc_register_address(&memo->longest);
    VALUE answer = each_into(list, memo);
    rb_gc_unregister_address(&memo->longest);
    xfree(memo);
    return answer;
}
/* the word before the struct is what the header of an object may hold there */
static VALUE inside(VALUE self, VALUE list) {
    (void)self;
    struct { long a, b, c, d; int e, f, g, count; memo_t memo; long after; } job = { 1, 2, 3, 4, 5, 6, 7, 1, { 0, 0, Qnil }, 8 };
    VALUE answer = each_into(list, &job.memo);
    return job.a + job.b + job.c + job.d + job.e + job.f + job.g + job.count + job.after == 37 ? answer : Qfalse;
}
static VALUE make(VALUE n) {
    memo_t *memo = ZALLOC(memo_t);
    memo->sum = FIX2LONG(n); memo->calls = 7;
    return (VALUE)memo;
}
static VALUE nothing(VALUE unused) { (void)unused; return Qnil; }
static VALUE rescued(VALUE unused, VALUE error) { (void)unused; (void)error; return Qnil; }
static VALUE take(VALUE word) {
    memo_t *memo = (memo_t *)word;
    VALUE answer = LONG2FIX(memo->sum * 10 + memo->calls);
    xfree(memo);
    return answer;
}
static VALUE from_protect(VALUE self, VALUE n) {
    (void)self;
    int state = 0;
    VALUE word = rb_protect(make, n, &state);
    if (state) rb_jump_tag(state);
    return take(word);
}
static VALUE from_ensure(VALUE self, VALUE n) { (void)self; return take(rb_ensure(make, n, nothing, Qnil)); }
static VALUE from_rescue(VALUE self, VALUE n) { (void)self; return take(rb_rescue(make, n, rescued, Qnil)); }

/* The same with a VALUE, which the block keeps after the call has returned. */
static VALUE collect(RB_BLOCK_CALL_FUNC_ARGLIST(yielded, data)) {
    (void)argc; (void)argv; (void)blockarg;
    rb_funcall(data, rb_intern("<<"), 1, yielded);
    return data;
}
static VALUE into(VALUE self, VALUE receiver, VALUE keep, VALUE data) {
    (void)self;
    return rb_block_call(receiver, RTEST(keep) ? rb_intern("keep") : rb_intern("each"), 0, NULL, collect, data);
}
void Init_own_pointers(void) {
    VALUE mod = rb_define_module("OwnPointers");
    rb_define_module_function(mod, "on_stack", on_stack, 1);
    rb_define_module_function(mod, "on_heap", on_heap, 1);
    rb_define_module_function(mod, "inside", inside, 1);
    rb_define_module_function(mod, "from_protect", from_protect, 1);
    rb_define_module_function(mod, "from_ensure", from_ensure, 1);
    rb_define_module_function(mod, "from_rescue", from_rescue, 1);
    rb_define_module_function(mod, "into", into, 3);
}
