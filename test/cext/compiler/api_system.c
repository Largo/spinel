/* The functions of lib/sp_cext_api.c on times, regular expressions, Marshal,
 * IO, threads, the garbage collector and at_exit. */
#include <ruby.h>
#include <ruby/re.h>
#include <ruby/io.h>
#include <ruby/thread.h>
#include <limits.h>
#include <time.h>

#define ONE(name) static VALUE t_##name(VALUE self, VALUE a) { return rb_##name(a); }
#define TWO(name) static VALUE t_##name(VALUE self, VALUE a, VALUE b) { return rb_##name(a, b); }
#define DEF(name, n) rb_define_module_function(m, #name, t_##name, n)

ONE(time_utc_offset) ONE(reg_regcomp) ONE(reg_last_match) ONE(reg_match_pre) ONE(reg_match_post) ONE(reg_match_last) ONE(reg_quote) TWO(reg_match) TWO(time_num_new) TWO(marshal_dump) ONE(marshal_load) TWO(io_write) ONE(io_flush)
ONE(io_get_io) ONE(io_check_io) TWO(io_addstr) ONE(io_gets) ONE(io_getbyte) TWO(io_ungetbyte) TWO(io_ungetc) ONE(io_eof) ONE(io_binmode) ONE(io_close)

static VALUE t_time_new(VALUE self, VALUE s, VALUE us) { return rb_time_new(NUM2TIMET(s), NUM2LONG(us)); }
static VALUE t_time_nano_new(VALUE self, VALUE s, VALUE ns) { return rb_time_nano_new(NUM2TIMET(s), NUM2LONG(ns)); }
static VALUE t_time_timespec_new(VALUE self, VALUE s, VALUE ns, VALUE zone) {
    const struct timespec ts = { .tv_sec = NUM2TIMET(s), .tv_nsec = NUM2LONG(ns) };
    return rb_time_timespec_new(&ts, zone == ID2SYM(rb_intern("utc")) ? INT_MAX - 1 : NIL_P(zone) ? INT_MAX : NUM2INT(zone));
}
static VALUE spec(struct timespec t) { return rb_assoc_new(TIMET2NUM(t.tv_sec), LONG2NUM(t.tv_nsec)); }
static VALUE val(struct timeval t) { return rb_assoc_new(TIMET2NUM(t.tv_sec), LONG2NUM((long)t.tv_usec)); }
static VALUE t_time_timespec(VALUE self, VALUE v) { return spec(rb_time_timespec(v)); }
static VALUE t_time_timespec_interval(VALUE self, VALUE v) { return spec(rb_time_timespec_interval(v)); }
static VALUE t_time_timeval(VALUE self, VALUE v) { return val(rb_time_timeval(v)); }
static VALUE t_time_interval(VALUE self, VALUE v) { return val(rb_time_interval(v)); }
static VALUE t_timespec_now(VALUE self) {
    struct timespec now;
    rb_timespec_now(&now);
    return llabs((long long)now.tv_sec - (long long)time(NULL)) <= 2 && now.tv_nsec >= 0 && now.tv_nsec < 1000000000 ? Qtrue : Qfalse;
}

static VALUE t_reg_new_str(VALUE self, VALUE s, VALUE opts) { return rb_reg_new_str(s, NUM2INT(opts)); }
static VALUE t_reg_nth_match(VALUE self, VALUE n, VALUE m) { return rb_reg_nth_match(NUM2INT(n), m); }

static VALUE t_io_puts(int argc, VALUE *argv, VALUE self) { return rb_io_puts(argc - 1, argv + 1, argv[0]); }
static VALUE t_io_print(int argc, VALUE *argv, VALUE self) { return rb_io_print(argc - 1, argv + 1, argv[0]); }
static VALUE t_io_printf(int argc, VALUE *argv, VALUE self) { return rb_io_printf(argc - 1, argv + 1, argv[0]); }
static VALUE t_reg_options(VALUE self, VALUE re) { return INT2NUM(rb_reg_options(re)); }
static VALUE t_p(VALUE self, VALUE v) { rb_p(v); return Qnil; }

static VALUE body(void *arg) {
    rb_thread_check_ints();
    rb_thread_schedule();
    rb_thread_local_aset(rb_thread_current(), rb_intern("set"), INT2FIX(8));
    return rb_ary_new_from_args(2, (VALUE)arg, rb_thread_local_aref(rb_thread_current(), rb_intern("set")));
}
static VALUE t_thread_create(VALUE self, VALUE v) {
    return rb_thread_create(body, (void *)v);
}
static VALUE t_thread_locals(VALUE self) {
    VALUE th = rb_thread_current();
    ID id = rb_intern("some_local");
    VALUE before = rb_thread_local_aref(th, id);
    rb_thread_local_aset(th, id, rb_str_new_cstr("kept"));
    return rb_ary_new_from_args(2, before, rb_thread_local_aref(th, id));
}
static VALUE locked(VALUE args) {
    rb_ary_push(args, rb_funcall(rb_ary_entry(args, 0), rb_intern("locked?"), 0));
    if (RARRAY_LEN(args) > 2) rb_raise(rb_eArgError, "while locked");
    return rb_ary_entry(args, 1);
}
static VALUE t_mutex(VALUE self) {
    VALUE mutex = rb_mutex_new(), list = rb_ary_new();
    rb_ary_push(list, rb_mutex_locked_p(mutex));
    rb_ary_push(list, rb_mutex_lock(mutex) == mutex ? Qtrue : Qfalse);
    rb_ary_push(list, rb_mutex_locked_p(mutex));
    rb_ary_push(list, rb_mutex_trylock(mutex));
    rb_ary_push(list, rb_mutex_unlock(mutex) == mutex ? Qtrue : Qfalse);
    rb_ary_push(list, rb_mutex_trylock(mutex));
    rb_mutex_unlock(mutex);
    rb_ary_push(list, rb_mutex_synchronize(mutex, locked, rb_ary_new_from_args(1, mutex)));
    rb_ary_push(list, rb_mutex_locked_p(mutex));
    return list;
}
static VALUE t_mutex_sleep(VALUE self, VALUE mutex, VALUE time) {
    rb_mutex_lock(mutex);
    VALUE slept = rb_mutex_sleep(mutex, time);
    return rb_ary_new_from_args(2, slept, rb_mutex_locked_p(rb_mutex_unlock(mutex)));
}
static VALUE t_mutex_raise(VALUE self, VALUE mutex) { return rb_mutex_synchronize(mutex, locked, rb_ary_new_from_args(2, mutex, Qnil)); }
static VALUE t_mutex_unlock(VALUE self, VALUE mutex) { return rb_mutex_unlock(mutex); }

static void *outside(void *arg) { *(int *)arg *= 2; return arg; }
static VALUE t_nogvl(VALUE self, VALUE n) {
    int v = NUM2INT(n);
    void *r = rb_nogvl(outside, &v, RUBY_UBF_IO, 0, 0);
    r = rb_thread_call_without_gvl(outside, r, RUBY_UBF_PROCESS, 0);
    r = rb_thread_call_without_gvl2(outside, r, 0, 0);
    return rb_ary_new_from_args(2, INT2FIX(v), r == &v ? Qtrue : Qfalse);
}
static VALUE t_native_thread(VALUE self) { return ruby_native_thread_p() ? Qtrue : Qfalse; }

static VALUE t_gc(VALUE self) {
    VALUE list = rb_ary_new(), kept = rb_str_new_cstr("kept");
    rb_ary_push(list, rb_gc_disable());
    rb_ary_push(list, rb_gc_disable());
    rb_ary_push(list, rb_gc_enable());
    rb_ary_push(list, rb_gc_enable());
    rb_gc_adjust_memory_usage(1000);
    rb_gc_adjust_memory_usage(-1000);
    rb_gc();
    rb_gc_start();
    rb_ary_push(list, rb_during_gc() ? Qtrue : Qfalse);
    rb_ary_push(list, kept);
    return list;
}
struct pair { VALUE a, b; };
static void pair_mark(void *p) { rb_gc_mark_maybe(((struct pair *)p)->a); rb_gc_mark_maybe(((struct pair *)p)->b); }
static const rb_data_type_t pair_type = { "pair", { pair_mark, RUBY_DEFAULT_FREE, 0 }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static VALUE t_pair(VALUE self, VALUE a, VALUE b) {
    struct pair *p;
    VALUE v = TypedData_Make_Struct(rb_const_get(self, rb_intern("Pair")), struct pair, &pair_type, p);
    p->a = rb_str_plus(a, b);
    p->b = 12345;
    return v;
}
static VALUE pair_first(VALUE self) { return ((struct pair *)rb_check_typeddata(self, &pair_type))->a; }
static VALUE t_memhash(VALUE self, VALUE a, VALUE b) {
    return rb_memhash(RSTRING_PTR(a), RSTRING_LEN(a)) == rb_memhash(RSTRING_PTR(b), RSTRING_LEN(b)) ? Qtrue : Qfalse;
}

static void at_end(VALUE v) { rb_io_puts(1, &v, rb_stdout); }
static VALUE t_set_end_proc(VALUE self, VALUE v) { rb_set_end_proc(at_end, rb_str_plus(rb_str_new_cstr("at exit: "), v)); return Qnil; }

void Init_api_system(void) {
    VALUE m = rb_define_module("ApiSystem");
    DEF(time_new, 2); DEF(time_nano_new, 2); DEF(time_timespec_new, 3); DEF(time_num_new, 2); DEF(time_utc_offset, 1);
    DEF(time_timespec, 1); DEF(time_timespec_interval, 1); DEF(time_timeval, 1); DEF(time_interval, 1); DEF(timespec_now, 0);
    DEF(reg_regcomp, 1); DEF(reg_last_match, 1); DEF(reg_match_pre, 1); DEF(reg_match_post, 1); DEF(reg_match_last, 1); DEF(reg_quote, 1); DEF(reg_options, 1);
    DEF(reg_match, 2); DEF(reg_new_str, 2); DEF(reg_nth_match, 2);
    DEF(marshal_dump, 2); DEF(marshal_load, 1); DEF(io_write, 2); DEF(io_flush, 1); DEF(io_get_io, 1); DEF(io_check_io, 1); DEF(io_addstr, 2); DEF(io_gets, 1); DEF(io_getbyte, 1); DEF(io_ungetbyte, 2); DEF(io_ungetc, 2);
    DEF(io_eof, 1); DEF(io_binmode, 1); DEF(io_close, 1); DEF(io_print, -1); DEF(io_printf, -1); DEF(io_puts, -1); DEF(p, 1);
    DEF(thread_create, 1); DEF(thread_locals, 0); DEF(mutex, 0); DEF(mutex_raise, 1); DEF(mutex_sleep, 2); DEF(mutex_unlock, 1); DEF(nogvl, 1); DEF(native_thread, 0);
    DEF(gc, 0); DEF(pair, 2); DEF(memhash, 2); DEF(set_end_proc, 1);
    VALUE pair = rb_define_class_under(m, "Pair", rb_cObject);
    rb_undef_alloc_func(pair);
    rb_define_method(pair, "first", pair_first, 0);
}
