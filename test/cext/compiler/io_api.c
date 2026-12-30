/* ruby/io.h: an IO's descriptor and mode, the checks, waiting, and descriptors of C's own. */
#include "ruby.h"
#include "ruby/io.h"
#include "ruby/thread.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static VALUE io_fd(VALUE self, VALUE io) {
    rb_io_t *fptr;
    GetOpenFile(rb_io_get_io(io), fptr);
    return INT2NUM(fptr->fd);
}
static VALUE io_descriptor(VALUE self, VALUE io) { return INT2NUM(rb_io_descriptor(io)); }
static VALUE io_modes(VALUE self, VALUE io) {
    rb_io_t *fptr;
    GetOpenFile(io, fptr);
    return rb_ary_new_from_args(3, INT2NUM(fptr->mode & FMODE_READWRITE),
        (fptr->mode & FMODE_SYNC) ? Qtrue : Qfalse, (rb_io_mode(io) & FMODE_READWRITE) == (fptr->mode & FMODE_READWRITE) ? Qtrue : Qfalse);
}
static VALUE io_check(VALUE self, VALUE io, VALUE write) {
    rb_io_t *fptr;
    GetOpenFile(io, fptr);
    if (RTEST(write)) rb_io_check_writable(fptr);
    else rb_io_check_readable(fptr);
    return Qtrue;
}
static VALUE io_nonblock(VALUE self, VALUE io) {
    rb_io_t *fptr;
    GetOpenFile(io, fptr);
    rb_io_set_nonblock(fptr);
    return (fcntl(fptr->fd, F_GETFL) & O_NONBLOCK) ? Qtrue : Qfalse;
}
static VALUE io_check_io(VALUE self, VALUE io) { return rb_io_check_io(io) == io ? Qtrue : rb_io_check_io(io); }
static VALUE io_closed(VALUE self, VALUE io) { return rb_io_closed_p(io); }
static VALUE io_path(VALUE self, VALUE io) { return rb_io_path(io); }
static VALUE io_stdio(VALUE self, VALUE io, VALUE text) {
    rb_io_t *fptr;
    GetOpenFile(io, fptr);
    FILE *file = rb_io_stdio_file(fptr);
    fputs(StringValueCStr(text), file);
    fflush(file);
    return Qnil;
}
/* the events that are ready within the seconds, by their descriptor */
static VALUE wait_fd(VALUE self, VALUE io, VALUE events, VALUE seconds) {
    struct timeval limit, *tv = NULL;
    if (!NIL_P(seconds)) { limit = rb_time_interval(seconds); tv = &limit; }
    int ready = rb_wait_for_single_fd(rb_io_descriptor(io), NUM2INT(events), tv);
    if (ready < 0) rb_sys_fail("rb_wait_for_single_fd");
    return INT2NUM(ready);
}
/* (a descriptor that was open: the select(2) CRuby waits with on macOS looks at none past the end of the process's
   table, and says of 1000 that nothing is ready) */
static VALUE wait_bad(VALUE self) {
    struct timeval none = { 0, 0 };
    int fds[2];
    if (rb_pipe(fds) < 0) rb_sys_fail("pipe");
    close(fds[0]); close(fds[1]);
    errno = 0;
    int ready = rb_wait_for_single_fd(fds[0], RB_WAITFD_IN, &none);
    return rb_ary_new_from_args(2, INT2NUM(ready), errno == EBADF ? Qtrue : Qfalse);
}
static VALUE wait_io(VALUE self, VALUE io, VALUE events, VALUE seconds) { return rb_io_wait(io, events, seconds); }
/* reads what comes with read(2), waiting for it where there is nothing yet */
static VALUE read_some(VALUE self, VALUE io, VALUE seconds) {
    char buf[64];
    int fd = rb_io_descriptor(io);
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) < 0)
        if (!rb_io_maybe_wait_readable(errno, io, seconds)) rb_sys_fail("read");
    return rb_str_new(buf, n);
}
static VALUE maybe_other(VALUE self, VALUE io) {
    return rb_ary_new_from_args(2, rb_io_maybe_wait(EBADF, io, INT2NUM(RUBY_IO_READABLE), Qnil),
        rb_io_maybe_wait(EINTR, io, INT2NUM(RUBY_IO_WRITABLE), Qnil));
}
static VALUE wait_errno(VALUE self, VALUE io) {
    int fd = rb_io_descriptor(io), again, other, interrupted;
    errno = EAGAIN; again = rb_io_wait_writable(fd);
    errno = EBADF; other = rb_io_wait_readable(fd);
    errno = EINTR; interrupted = rb_io_wait_readable(fd);
    return rb_ary_new_from_args(3, INT2NUM(again), INT2NUM(other), INT2NUM(interrupted));
}
static VALUE wait_closed(VALUE self) { rb_io_wait_readable(-1); return Qnil; }
static VALUE own_pipe(VALUE self) {
    int fds[2], copy;
    char buf[8] = "";
    if (rb_pipe(fds) < 0) rb_sys_fail("pipe");
    copy = rb_cloexec_dup(fds[1]);
    int cloexec = (fcntl(fds[0], F_GETFD) & FD_CLOEXEC) && (fcntl(copy, F_GETFD) & FD_CLOEXEC);
    rb_update_max_fd(copy);
    if (write(copy, "ok", 2) != 2 || read(fds[0], buf, 8) != 2) rb_sys_fail("pipe");
    close(fds[0]); close(fds[1]); close(copy);
    int null = rb_cloexec_open("/dev/null", O_RDONLY, 0);
    cloexec = cloexec && (fcntl(null, F_GETFD) & FD_CLOEXEC);
    close(null);
    return rb_ary_new_from_args(2, rb_str_new_cstr(buf), cloexec ? Qtrue : Qfalse);
}
static VALUE calls(VALUE self, VALUE path) {
    VALUE io = rb_file_open(StringValueCStr(path), "w+"), list = rb_ary_new();
    VALUE words[2] = { rb_str_new_cstr("%s-%s\n"), rb_str_new_cstr("x") }, more[3] = { words[0], words[1], INT2FIX(5) };
    rb_io_addstr(io, rb_str_new_cstr("one\n"));
    rb_io_print(1, &words[1], io);
    rb_io_printf(3, more, io);
    rb_io_flush(io);
    rb_funcall(io, rb_intern("rewind"), 0);
    rb_ary_push(list, rb_io_gets(io));
    rb_ary_push(list, rb_io_getbyte(io));
    rb_io_ungetbyte(io, INT2FIX('y'));
    rb_ary_push(list, rb_io_eof(io));
    rb_ary_push(list, rb_io_gets(io));
    rb_ary_push(list, rb_io_eof(io));
    rb_io_close(io);
    rb_ary_push(list, rb_io_closed_p(io));
    return list;
}

void Init_io_api(void) {
    VALUE mod = rb_define_module("CextIO");
    rb_define_singleton_method(mod, "fd", io_fd, 1);
    rb_define_singleton_method(mod, "descriptor", io_descriptor, 1);
    rb_define_singleton_method(mod, "modes", io_modes, 1);
    rb_define_singleton_method(mod, "check", io_check, 2);
    rb_define_singleton_method(mod, "nonblock", io_nonblock, 1);
    rb_define_singleton_method(mod, "check_io", io_check_io, 1);
    rb_define_singleton_method(mod, "closed", io_closed, 1);
    rb_define_singleton_method(mod, "path", io_path, 1);
    rb_define_singleton_method(mod, "stdio", io_stdio, 2);
    rb_define_singleton_method(mod, "wait_fd", wait_fd, 3);
    rb_define_singleton_method(mod, "wait_bad", wait_bad, 0);
    rb_define_singleton_method(mod, "wait_io", wait_io, 3);
    rb_define_singleton_method(mod, "read_some", read_some, 2);
    rb_define_singleton_method(mod, "maybe_other", maybe_other, 1);
    rb_define_singleton_method(mod, "wait_errno", wait_errno, 1);
    rb_define_singleton_method(mod, "wait_closed", wait_closed, 0);
    rb_define_singleton_method(mod, "own_pipe", own_pipe, 0);
    rb_define_singleton_method(mod, "calls", calls, 1);
}
