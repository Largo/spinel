/* What C waits with: the descriptor waits, a blocking function without the GVL, and the thread functions. Each wait
 * has an end of its own, so that one nothing interrupts is told by its answer. */
#include <ruby.h>
#include <ruby/io.h>
#include <ruby/thread.h>
#include <poll.h>

static struct timeval *limit(VALUE seconds, struct timeval *tv) {
    if (NIL_P(seconds)) return NULL;
    *tv = rb_time_interval(seconds);
    return tv;
}
static VALUE wait_fd(VALUE self, VALUE io, VALUE seconds) {
    struct timeval tv;
    return INT2NUM(rb_wait_for_single_fd(rb_io_descriptor(io), RB_WAITFD_IN, limit(seconds, &tv)));
}
static VALUE wait_urgent(VALUE self, VALUE io, VALUE seconds) {
    struct timeval tv;
    return INT2NUM(rb_wait_for_single_fd(rb_io_descriptor(io), RB_WAITFD_PRI, limit(seconds, &tv)));
}
static VALUE wait_io(VALUE self, VALUE io, VALUE seconds) {
    return rb_io_wait(io, INT2NUM(RUBY_IO_READABLE), seconds);
}
static VALUE maybe_wait(VALUE self, VALUE io, VALUE seconds) {
    return INT2NUM(rb_io_maybe_wait_readable(EAGAIN, io, seconds));
}
/* (no end; it goes by the errno of a read that failed, which asking for the descriptor leaves) */
static VALUE wait_readable(VALUE self, VALUE io) {
    errno = EAGAIN;
    return INT2NUM(rb_io_wait_readable(rb_io_descriptor(io)));
}
struct select { rb_fdset_t set; int max; struct timeval *limit; };
static VALUE select_body(VALUE data) {
    struct select *s = (struct select *)data;
    return INT2NUM(rb_thread_fd_select(s->max, &s->set, NULL, NULL, s->limit));
}
static VALUE select_done(VALUE data) { rb_fd_term(&((struct select *)data)->set); return Qnil; }
static VALUE select_ios(VALUE self, VALUE ios, VALUE seconds) {
    struct timeval tv;
    struct select s = {.limit = limit(seconds, &tv)};
    rb_fd_init(&s.set);
    for (long i = 0; i < RARRAY_LEN(ios); i++) {
        const int fd = rb_io_descriptor(rb_ary_entry(ios, i));
        rb_fd_set(fd, &s.set);
        if (fd >= s.max) s.max = fd + 1;
    }
    return rb_ensure(select_body, (VALUE)&s, select_done, (VALUE)&s);
}
static VALUE nap(VALUE self, VALUE io, VALUE seconds) {
    struct timeval tv;
    return INT2NUM(rb_thread_fd_select(0, NULL, NULL, NULL, limit(seconds, &tv)));
}
/* A blocking function: one with an unblock function of its own, one that a signal interrupts */
struct native { int milliseconds, stop, result; };
static void *native_spin(void *data) {
    struct native *n = data;
    for (int left = n->milliseconds; left > 0 && !__atomic_load_n(&n->stop, __ATOMIC_ACQUIRE); left -= 5) poll(NULL, 0, 5);
    n->result = __atomic_load_n(&n->stop, __ATOMIC_ACQUIRE) ? -1 : 0;
    return NULL;
}
static void native_stop(void *data) { __atomic_store_n(&((struct native *)data)->stop, 1, __ATOMIC_RELEASE); }
static VALUE native_flag(VALUE self, VALUE io, VALUE seconds) {
    struct native n = {.milliseconds = (int)(NUM2DBL(seconds) * 1000)};
    rb_thread_call_without_gvl(native_spin, &n, native_stop, &n);
    return INT2NUM(n.result);
}
static void *native_poll(void *data) {
    struct native *n = data;
    n->result = poll(NULL, 0, n->milliseconds);
    return NULL;
}
static VALUE native_io(VALUE self, VALUE io, VALUE seconds) {
    struct native n = {.milliseconds = (int)(NUM2DBL(seconds) * 1000)};
    rb_thread_call_without_gvl(native_poll, &n, RUBY_UBF_IO, NULL);
    return INT2NUM(n.result);
}
static VALUE check_ints(VALUE self, VALUE io, VALUE seconds) {
    for (int left = (int)(NUM2DBL(seconds) * 1000); left > 0; left -= 5) { poll(NULL, 0, 5); rb_thread_check_ints(); }
    return INT2NUM(0);
}
static VALUE schedule(VALUE self) { rb_thread_schedule(); return Qtrue; }
static VALUE current(VALUE self) { return rb_thread_current(); }
static VALUE store(VALUE self, VALUE name, VALUE value) {
    const VALUE before = rb_thread_local_aref(rb_thread_current(), SYM2ID(name));
    rb_thread_local_aset(rb_thread_current(), SYM2ID(name), value);
    return rb_ary_new_from_args(2, before, rb_thread_local_aref(rb_thread_current(), SYM2ID(name)));
}

void Init_waits(void) {
    VALUE mod = rb_define_module("Waits");
    rb_define_singleton_method(mod, "wait_fd", wait_fd, 2);
    rb_define_singleton_method(mod, "wait_urgent", wait_urgent, 2);
    rb_define_singleton_method(mod, "wait_io", wait_io, 2);
    rb_define_singleton_method(mod, "maybe_wait", maybe_wait, 2);
    rb_define_singleton_method(mod, "wait_readable", wait_readable, 1);
    rb_define_singleton_method(mod, "select", select_ios, 2);
    rb_define_singleton_method(mod, "nap", nap, 2);
    rb_define_singleton_method(mod, "native_flag", native_flag, 2);
    rb_define_singleton_method(mod, "native_io", native_io, 2);
    rb_define_singleton_method(mod, "check_ints", check_ints, 2);
    rb_define_singleton_method(mod, "schedule", schedule, 0);
    rb_define_singleton_method(mod, "current", current, 0);
    rb_define_singleton_method(mod, "store", store, 2);
}
