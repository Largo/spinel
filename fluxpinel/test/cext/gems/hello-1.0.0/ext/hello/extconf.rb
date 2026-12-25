require "mkmf"

have_func("rb_hash_new_capa", "ruby.h")
have_func("rb_no_such_function", "ruby.h")
have_func("strnlen", "string.h")
# checks that link a program with the headers of the C API in it
have_func("memmem", ["ruby.h", "string.h"])
check_sizeof("long long", "ruby.h")
abort "have_header" unless have_header("counted.h")
abort "find_header" unless find_header("counted.h", __dir__)
append_cflags("-Wall")

create_makefile("hello/hello")
