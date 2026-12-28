/* A thread that C makes, for a program that names no class of threads. */
#include <ruby.h>
#include <ruby/thread.h>

static VALUE body(void *data) {
    VALUE block = (VALUE)data;
    rb_thread_schedule();
    return rb_funcall(block, rb_intern("call"), 1, rb_thread_current());
}
static VALUE make(VALUE self) {
    const VALUE block = rb_block_proc();
    rb_ivar_set(self, rb_intern("block"), block);   /* (the thread's argument is no reference to it) */
    return rb_thread_create(body, (void *)block);
}
void Init_made_thread(void) { rb_define_singleton_method(rb_define_module("MadeThread"), "make", make, 0); }
