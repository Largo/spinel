# C extensions of gems

Fluxpinel loads the C extension of a gem: msgpack, oj and mini_racer run
with the source of the gem as it is.

```sh
gem install msgpack          # with any Ruby, or unpack the gem under GEM_HOME/gems
xpin ext msgpack             # build its C extension for Fluxpinel
ruby -e 'require "msgpack"; p MessagePack.unpack(MessagePack.pack([1, "a"]))'
```

## How it works

A C extension calls the C API of CRuby (`rb_define_method`, `rb_funcall`,
...). spinel has that API in `include/ruby.h` and `lib/sp_cext*.c`: a
`VALUE` is a handle of a table of the runtime, not a pointer to an object,
so the macros of CRuby's headers that read the layout of an object are
functions here. A library that was compiled with CRuby's headers cannot be
loaded; the extension is compiled again with the headers of spinel.

`xpin ext GEM` does that. It runs the `extconf.rb` of the gem in Fluxpinel
with a `mkmf` of its own (`lib/fluxpinel/cext/mkmf.rb`), which compiles the
C and C++ files and links

    GEM_HOME/extensions/fluxpinel-1/GEM-VERSION/FEATURE.so

beside the libraries that RubyGems builds for each CRuby. `have_func` of a
function of the C API answers by the headers of spinel and by the symbols
of the interpreter, so an extension takes the path it has for a Ruby with
no such function. `xpin ext` fails with the names when the library calls a
function that Fluxpinel does not have.

A `require` that finds no Ruby file looks for such a library
(`src/cext.c`). The headers put a mark in the library, and Fluxpinel opens
no library without it: a library for CRuby in the same place is a
LoadError that names `xpin ext`.

For some gems Fluxpinel has the extension as a Ruby file of its own
(`lib/msgpack/msgpack.rb`, `lib/fast_blank.rb` and others), so that they
run with nothing built. Once `xpin ext GEM` has built the extension, the
`require` takes the library, not that file.

The binary links the runtime of spinel for C extensions
(`libspinel_cext_rt_mt.a`) and has the C API in its dynamic symbols.
`make CEXT=0` builds a Fluxpinel with no C extension; a host build and a
binary of `xpin build` have none.

## What is different from CRuby

- A String is UTF-8 or binary. `rb_enc_str_new` with UTF-16 or ISO-8859-1
  gives the same text in UTF-8.
- `RARRAY_PTR` and `RARRAY_CONST_PTR` are a copy of the elements: a write
  to it reaches no Array. `RSTRING_PTR` is the bytes of the String.
- A call through the C API costs more than in CRuby (each `VALUE` goes
  through the handle table): msgpack and oj are about 4 to 6 times slower
  than under CRuby on small documents.
- While a C function waits with `rb_thread_call_without_gvl`, the other
  Ruby threads of the interpreter wait too.
- A C function that runs under `rb_thread_call_without_gvl`, calls back
  with `rb_thread_call_with_gvl` and starts a second call without the lock
  from there loses the unblock function of the first call.
- mini_racer: V8 counts the stack of its thread from the top, where the
  thread-local variables of the runtime are (about 1.1 MiB).
  `lib/mini_racer_loader.rb` of Fluxpinel stands in for the loader of the
  gem: it loads the library of `xpin ext mini_racer` and sets V8's
  `stack_size` flag for that.

## Gems with a Rust extension

A gem such as commonmarker has its native part in Rust. That code talks to
CRuby through the crates magnus and rb-sys, which read CRuby's own headers
and the layout of its objects, so it cannot be built against Fluxpinel's
`ruby.h`.

For such a gem Fluxpinel can carry a stand-in under
`lib/fluxpinel/cext/rust/NAME/`: a small crate that puts the same Rust
library behind a plain C interface, and a `glue.c` that defines the gem's
methods with it. `xpin ext NAME` builds it: the gem's extconf.rb calls
`create_rust_makefile`, and Fluxpinel's `rb_sys/mkmf` runs cargo on the
stand-in (with the gem's own Cargo.lock, so the library versions are the
gem's) and links the result with the glue. The gem's Ruby files are used as
they are. This needs cargo on the machine, as an install of the gem from
source does under CRuby.

There is a stand-in for:

- commonmarker 3.0 (comrak): `to_html` and `to_commonmark` of a String with
  all options and the syntax highlighter give CRuby's output and errors.
  `Commonmarker.parse` and `Commonmarker::Node` are not there and raise
  NotImplementedError.

For a Rust gem with no stand-in, `xpin ext` stops and says so.

bootsnap needs no build: its extension only caches CRuby's compiled code, and
`lib/bootsnap/bootsnap.rb` of Fluxpinel stands in for it, so that
`require "bootsnap/setup"` loads and leaves both caches off.

## Tests

`make test-cext` builds the gem of `test/cext` with `xpin ext` and runs
`test/cext/main.rb`, also under the GC stress mode. The expected output is
that of CRuby with the same extension.
