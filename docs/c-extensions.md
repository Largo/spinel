# C extensions of gems in compiled programs

A program that `spinel` compiles can use a gem whose methods are written in C
against CRuby's `ruby.h`. The gem's C is compiled from source against Spinel's
own headers (`include/ruby.h`, `include/ruby/`) and linked into the program: no
CRuby is involved when the program runs, and a call from Ruby into C is a
direct call ([internals/cext-values.md](internals/cext-values.md)). A CRuby
binary (`.so`, `.bundle`, a precompiled platform gem) cannot be loaded.

## In a spin project

A dependency that has `ext/**/extconf.rb` is built by `spin build`, with the
gem's Ruby files unmodified:

```toml
[dependencies]
msgpack = { git = "https://github.com/msgpack/msgpack-ruby", ref = "v1.8.8" }
```

The build of the extension needs a CRuby (`ruby` on the `PATH`, or the one
`SPIN_CEXT_RUBY` names) to run the gem's `extconf.rb`, whose checks
(`have_func`, `have_header`, ...) ask Spinel's headers and runtime and not that
Ruby's. A package that names its C sources in `spin.toml` (`[cext.NAME]`) needs
none. The result is cached.

## By hand

```sh
spinel-cext-build --flags GEM_DIRECTORY CACHE_DIRECTORY cc
```

prints one line for each flag `spinel` needs, `include<TAB>DIR` for `-I DIR` and
`link<TAB>FILE` for `--link FILE`; add `-I GEM_DIRECTORY/lib` for the gem's Ruby.

## How it works

The build runs the extension's `Init_*` once, against a recorder that writes
down the classes, methods and constants it defines
([internals/cext-recorder.md](internals/cext-recorder.md)). The compiler reads
that as declarations, so a method written in C is called, checked and resolved
as one written in Ruby. The C code is scanned for the method names it calls
(`rb_funcall(obj, rb_intern("to_s"), 0)`), and each gets a compiled call site:
this is what an extension costs in compile time, about a tenth of a second for
each name.

## Gems tried

Each has a program under `test/cext/gems/` that prints the same with `spinel`
and with CRuby 4.0, also with the collector's stress modes. No CI job runs them,
since the gems come from rubygems.org:

```sh
GATE_RUBY=/path/to/ruby4 make cext-gems-test GEMS="msgpack oj"
```

@@TABLE@@

## What an extension cannot do

- Read CRuby's object layout (`RSTRING(s)->ptr`, `RARRAY(a)->len`, `RBASIC`):
  the accessors (`RSTRING_PTR`, `RARRAY_LEN`, `rb_ary_entry`) work.
- Define methods, classes or constants outside `Init_*`: what there is, is
  known when the program is compiled.
- Read, in `Init_*`, what it made there (the elements of an Array it filled, the
  answer of a method it called). Making it, keeping it in a C variable and
  binding it to a constant all work.
- Use a function of the C API that Spinel does not have. The build names it.
@@LIMITS@@
