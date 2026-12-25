require "mkmf"

have_func("rb_hash_new_capa", "ruby.h")
have_func("rb_no_such_function", "ruby.h")
have_func("strnlen", "string.h")
append_cflags("-Wall")

create_makefile("hello/hello")
