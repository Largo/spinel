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

### Whole gem

| Area | Gems |
|---|---|
| Data formats | msgpack 1.8.8, oj 3.17.8, yajl-ruby 1.4.5, cbor 0.6.2.2, simdjson 1.0.1 |
| Text | redcarpet 3.6.1, commonmarker 0.23.11, rdiscount 2.2.7.5, rinku 2.0.6, escape_utils 1.3.0, fast_xs 0.8.0, fast_blank 1.0.1, unf_ext 0.0.9.1 |
| Compression | brotli 0.9.3, zstd-ruby 2.1.0, lz4-ruby 0.3.3, snappy 0.5.2 |
| Passwords, signatures, checksums | bcrypt 3.1.22, bcrypt_pbkdf 1.1.2, ed25519 1.4.0, xxhash 0.7.0, digest-crc 0.7.0, murmurhash3 0.1.7 |
| Network | nio4r 2.8.1, http_parser.rb 0.8.1, hiredis 0.6.3 |
| Algorithms | jaro_winkler 1.7.1, levenshtein 0.2.2, damerau-levenshtein 1.3.3, blurhash 0.1.8, strptime 0.2.5 |

- oj: a program that requires it takes three to four minutes to compile. The
  extension calls methods whose names it gets from the program, so every method
  of the program and of the libraries oj requires (date, bigdecimal, stringio)
  is compiled for such a call. `Oj::Bag` for a class the program does not have,
  and `json/add/rational` required inside a method beside oj, raise.
- msgpack: reading an Integer past 64 bits back through `MessagePack::Bigint`
  needs `--int-overflow=promote`. So do murmurhash3 and digest-crc's CRC64 in
  their pure Ruby variants.

### Part of the gem

| Gem | Works | Does not |
|---|---|---|
| ox 2.14.30 | parse, load, dump, SAX, Builder, locate | object mode with `effort: :auto_define`, which makes classes while it runs |
| json 3.3.2 | the parser and generator extensions | `require "json"` takes Spinel's own json |
| racc 1.8.1 | generated parsers with `racc/cparse` | the generator |
| erb 6.1.0, cgi 0.5.2 | `erb/escape`, `cgi/escape` | the rest of both, which Spinel has packages for |
| numo-narray 0.9.2.1 | arrays, views, arithmetic, reductions, linear algebra, random numbers | `Numo::Struct`; the extension takes about six minutes to build |
| puma 8.2.1 | `HttpParser`, `MiniSSL`, `IOBuffer` | the server |
| unicorn 6.1.0 | `HttpParser`, responses | the server, `Unicorn::Waiter` |
| thin 2.0.1 | the parser, Request, Response | the server was not tried |
| websocket-driver 0.9.2 | handshakes, reading frames, the mask | sending a hybi frame appends to a String literal, which is frozen here |
| hiredis-client 0.32.0 | connections, also over TLS | `require "hiredis-client"`, for redis-client's Ruby |
| trilogy 2.13.3 | connections, queries, casts, errors, timeouts | `require "trilogy"`: its error classes are made from a computed superclass and a computed text; the program states them itself |
| raindrops 0.20.1 | counters, the listener statistics | `InetDiagSocket`, `Raindrops::Struct`, the middleware |
| bootsnap 1.27.1 | the calls of its extension | `supported?` is false: a compiled program loads no files to cache |
| posix-spawn 0.3.15 | `spawn`, `popen4`, `system`, backticks | `POSIX::Spawn::Child`, which appends to a String literal |

### Not at all

- RedCloth 4.4.0 and eventmachine 1.2.7 build, but their Ruby does not run:
  RedCloth extends single objects with a module chosen while it runs,
  eventmachine autoloads files that need gems it does not ship.
- google-protobuf, ffi and stackprof use parts of CRuby that Spinel does not
  have (classes made at run time, closures made by libffi, profiling frames).
- kgio needs objects of a class it defines below `IO`.
- date, bigdecimal, strscan and stringio: Spinel has packages of these names,
  and `require` takes those.

## What an extension cannot do

- Read CRuby's object layout (`RSTRING(s)->ptr`, `RARRAY(a)->len`, `RBASIC`):
  the accessors (`RSTRING_PTR`, `RARRAY_LEN`, `rb_ary_entry`) work.
- Share an Array's memory: `RARRAY_PTR` points to a buffer of the elements.
  What C writes there is in the Array when Ruby code runs next and when the
  call returns; what Ruby code changes shows once C asks for the pointer
  again. A write through a `RARRAY_CONST_PTR` that was cast reaches no Array.
- Define methods, classes or constants outside `Init_*`: what there is, is
  known when the program is compiled.
- Read, in `Init_*`, what it made there (the elements of an Array it filled, the
  answer of a method it called). Making it, keeping it in a C variable and
  binding it to a constant all work.
- Use a function of the C API that Spinel does not have. The build names it.
- Call a method by a name, or with a number of arguments, that the scan of its C
  does not find: the call raises NotImplementedError, which names both.
- Share its own name (`parser` of `create_makefile("json/parser")`) or that of its
  `Init_` function with another extension of the program: the compiler refuses
  the two. Other C functions and variables may share theirs.
- Make an object of a class that it defines below `IO`, or call `super`
  (`rb_call_super`): both raise NotImplementedError.
- Append to a String literal of the program: literals are frozen, as in a file
  that begins with `# frozen_string_literal: true`.
- Block in a function of its own (`rb_thread_call_without_gvl`) without holding
  one of the program's OS workers (as many as there are cores, or
  `SPINEL_WORKERS`) until it returns. While such calls hold all of them no
  other thread runs, and with one worker `Timeout` does not end the call. In a
  program without threads a trap runs when the function has returned. The waits
  for a descriptor (`rb_wait_for_single_fd`, `rb_io_wait`,
  `rb_thread_fd_select`) hold no worker; a signal, `Timeout` and `Thread#raise`
  end them.

A program that links an extension with `rb_thread_create` is built as one that
uses `Thread`.

A method of the extension that defines methods when the program calls it
(`Oj.mimic_JSON`) works if the recorder could run it without arguments; see
[limitations.md](limitations.md).
