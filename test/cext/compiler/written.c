#include <ruby.h>
#include <ruby/io.h>

/* A class whose write keeps what it is given, and IO's methods as its own (zstd-ruby's streams). */
static VALUE sink_write(int argc, VALUE *argv, VALUE self) {
    VALUE all = rb_iv_get(self, "@all");
    long total = 0;
    if (NIL_P(all)) all = rb_iv_set(self, "@all", rb_ary_new());
    for (int i = 0; i < argc; i++) {
        VALUE text = rb_obj_as_string(argv[i]);
        rb_ary_push(all, rb_str_dup(text));
        total += RSTRING_LEN(text);
    }
    return LONG2NUM(total);
}
static VALUE sink_all(VALUE self) { return rb_iv_get(self, "@all"); }

static VALUE put(int argc, VALUE *argv, VALUE self) { (void)self; return rb_io_puts(argc - 1, argv + 1, argv[0]); }
static VALUE print(int argc, VALUE *argv, VALUE self) { (void)self; return rb_io_print(argc - 1, argv + 1, argv[0]); }
static VALUE format(int argc, VALUE *argv, VALUE self) { (void)self; return rb_io_printf(argc - 1, argv + 1, argv[0]); }
static VALUE add(VALUE self, VALUE io, VALUE s) { (void)self; return rb_io_addstr(io, s); }

void Init_written(void) {
    VALUE mod = rb_define_module("Written");
    VALUE sink = rb_define_class_under(mod, "Sink", rb_cObject);
    rb_define_method(sink, "write", sink_write, -1);
    rb_define_method(sink, "<<", rb_io_addstr, 1);
    rb_define_method(sink, "puts", rb_io_puts, -1);
    rb_define_method(sink, "print", rb_io_print, -1);
    rb_define_method(sink, "printf", rb_io_printf, -1);
    rb_define_method(sink, "all", sink_all, 0);
    rb_define_module_function(mod, "put", put, -1);
    rb_define_module_function(mod, "print", print, -1);
    rb_define_module_function(mod, "format", format, -1);
    rb_define_module_function(mod, "add", add, 2);
}
