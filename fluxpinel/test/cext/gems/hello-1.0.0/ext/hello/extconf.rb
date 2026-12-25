require "mkmf"

have_func("rb_hash_new_capa", "ruby.h")
have_func("rb_no_such_function", "ruby.h")
have_func("strnlen", "string.h")
abort "have_header" unless have_header("counted.h")
abort "find_header" unless find_header("counted.h", __dir__)
append_cflags("-Wall")

create_makefile("hello/hello")
