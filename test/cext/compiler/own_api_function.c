/* An extension that brings functions the API has by now, as a gem does for an older Ruby. */
#include <ruby.h>
#include <time.h>

void rb_timespec_now(struct timespec *ts) { clock_gettime(CLOCK_REALTIME, ts); }
VALUE rb_ary_join(VALUE ary, VALUE sep) { return rb_funcall(ary, rb_intern("join"), 1, sep); }

static VALUE now_p(VALUE self) {
    struct timespec ts = { 0, 0 };
    rb_timespec_now(&ts);
    return ts.tv_sec > 1700000000 ? Qtrue : Qfalse;
}
static VALUE joined(VALUE self, VALUE ary) { return rb_ary_join(ary, rb_str_new_cstr("-")); }

void Init_own_api_function(void) {
    VALUE m = rb_define_module("OwnApi");
    rb_define_singleton_method(m, "now?", now_p, 0);
    rb_define_singleton_method(m, "joined", joined, 1);
}
