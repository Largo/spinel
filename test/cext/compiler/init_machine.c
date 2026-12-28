/* What Init_* asks of the clock and the machine, a String it fills in place,
 * and a class below IO. */
#include <ruby.h>
#include <ruby/io.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

static VALUE date;
static char *date_bytes;
static time_t asked;

static VALUE fill(VALUE self, VALUE seconds) {
    time_t at = NUM2LL(seconds);
    struct tm tm;
    gmtime_r(&at, &tm);
    snprintf(date_bytes, 20, "%04d-%02d-%02d %02d:%02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return date;
}
static VALUE late(VALUE self) {
    return time(NULL) - asked < 3600 ? Qtrue : Qfalse;
}
static VALUE page(VALUE self) {
    return LONG2NUM(sysconf(_SC_PAGESIZE));
}
static VALUE over(VALUE klass, VALUE fd) {
    return rb_funcall(klass, rb_intern("for_fd"), 1, fd);
}
static VALUE twice(VALUE self) {
    rb_io_t *fptr;
    GetOpenFile(self, fptr);
    return INT2NUM(rb_io_descriptor(self) * 2);
}

static VALUE raw_new(VALUE klass) {
    VALUE argv[3];
    argv[0] = argv[1] = argv[2] = INT2FIX(1);
    return rb_call_super(3, argv);
}

void Init_init_machine(void) {
    VALUE module = rb_define_module("InitMachine"), klass;
    struct timespec now;

    date = rb_str_new(NULL, 19);
    rb_gc_register_mark_object(date);
    date_bytes = RSTRING_PTR(date);
    asked = time(NULL);
    clock_gettime(CLOCK_MONOTONIC, &now);
    fill(Qnil, INT2FIX(0));
    rb_define_const(module, "LENGTH", LONG2NUM(RSTRING_LEN(date)));
    rb_define_const(module, "PAGE", LONG2NUM(sysconf(_SC_PAGESIZE)));
    rb_define_const(module, "CLOCK", now.tv_sec >= 0 ? Qtrue : Qfalse);
    rb_define_module_function(module, "fill", fill, 1);
    rb_define_module_function(module, "late?", late, 0);
    rb_define_module_function(module, "page", page, 0);

    klass = rb_define_class_under(module, "Waiter", rb_cIO);
    rb_define_singleton_method(klass, "over", over, 1);
    rb_define_method(klass, "twice", twice, 0);
    rb_require("socket");
    klass = rb_define_class_under(module, "Raw", rb_const_get(rb_cObject, rb_intern("Socket")));
    rb_define_singleton_method(klass, "new", raw_new, 0);
}
