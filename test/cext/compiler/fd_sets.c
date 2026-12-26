#include <ruby.h>
#include <ruby/io.h>
#include <ruby/thread.h>

/* the set as a String of the descriptors below limit that it holds */
static VALUE held(const rb_fdset_t *set, int limit) {
  VALUE out = rb_ary_new();
  for (int fd = 0; fd < limit; fd++) if (rb_fd_isset(fd, set)) rb_ary_push(out, INT2FIX(fd));
  return out;
}
static VALUE sets(VALUE self) {
  rb_fdset_t a, b;
  VALUE out = rb_ary_new();
  (void)self;
  rb_fd_init(&a); rb_fd_init(&b);
  rb_ary_push(out, INT2FIX(rb_fd_max(&a)));
  rb_ary_push(out, held(&a, 2000));
  rb_fd_set(3, &a); rb_fd_set(64, &a); rb_fd_set(1500, &a); rb_fd_set(0, &a);
  rb_ary_push(out, held(&a, 2000));
  rb_ary_push(out, INT2FIX(rb_fd_max(&a)));
  rb_fd_clr(64, &a); rb_fd_clr(65, &a); rb_fd_clr(9000, &a);
  rb_ary_push(out, held(&a, 2000));
  rb_fd_dup(&b, &a);
  rb_fd_zero(&a);
  rb_ary_push(out, held(&a, 2000));
  rb_ary_push(out, INT2FIX(rb_fd_max(&a)));
  rb_ary_push(out, held(&b, 2000));
  fd_set small;
  FD_ZERO(&small); FD_SET(7, &small); FD_SET(200, &small);
  rb_fd_copy(&b, &small, 201);
  rb_ary_push(out, held(&b, 2000));
  rb_ary_push(out, INT2FIX(rb_fd_max(&b)));
  rb_ary_push(out, FD_ISSET(200, rb_fd_ptr(&b)) ? Qtrue : Qfalse);
  rb_fd_term(&a); rb_fd_term(&b);
  rb_ary_push(out, rb_fd_ptr(&a) ? Qtrue : Qfalse);
  return out;
}
/* which of the reader and the writer rb_fd_select and rb_thread_fd_select find ready */
static VALUE ready(VALUE self, VALUE reader, VALUE writer, VALUE threads) {
  int r = NUM2INT(reader), w = NUM2INT(writer), max = (r > w ? r : w) + 1;
  rb_fdset_t reading, writing;
  struct timeval timeout = {0, 1000};
  (void)self;
  rb_fd_init(&reading); rb_fd_init(&writing);
  rb_fd_set(r, &reading); rb_fd_set(w, &writing);
  int count = RTEST(threads) ? rb_thread_fd_select(max, &reading, &writing, NULL, &timeout)
                             : rb_fd_select(max, &reading, &writing, NULL, &timeout);
  VALUE out = rb_ary_new_from_args(3, INT2NUM(count), rb_fd_isset(r, &reading) ? Qtrue : Qfalse,
                                   rb_fd_isset(w, &writing) ? Qtrue : Qfalse);
  rb_fd_term(&reading); rb_fd_term(&writing);
  return out;
}
static VALUE wait_for(VALUE self, VALUE fd, VALUE events, VALUE milliseconds) {
  struct timeval timeout = {0, 0};
  (void)self;
  if (!NIL_P(milliseconds)) timeout.tv_usec = NUM2INT(milliseconds) * 1000;
  int result = rb_wait_for_single_fd(NUM2INT(fd), NUM2INT(events), NIL_P(milliseconds) ? NULL : &timeout);
  if (result < 0) rb_sys_fail("wait");
  return INT2NUM(result);
}
static VALUE wait_plain(VALUE self, VALUE reader, VALUE writer) {
  (void)self;
  return rb_ary_new_from_args(2, INT2NUM(rb_thread_wait_fd(NUM2INT(reader))), INT2NUM(rb_thread_fd_writable(NUM2INT(writer))));
}

void Init_fd_sets(void) {
  VALUE m = rb_define_module("FdSets");
  rb_define_module_function(m, "sets", sets, 0);
  rb_define_module_function(m, "ready", ready, 3);
  rb_define_module_function(m, "wait_for", wait_for, 3);
  rb_define_module_function(m, "wait_plain", wait_plain, 2);
  rb_define_const(m, "READ", INT2FIX(RB_WAITFD_IN));
  rb_define_const(m, "WRITE", INT2FIX(RUBY_IO_WRITABLE));
}
