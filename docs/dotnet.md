# The C# (.NET) back end

`spinel --emit-cs app.rb` runs Spinel's whole front end (parse, whole-program
type inference, desugaring) and then writes **C#** instead of C. Then
`tools/spinel-cs` builds the C# with the .NET SDK, either into a JIT-run
assembly or, with `--aot`, into a NativeAOT single native executable.

```sh
make                                     # builds spinel, which now includes the C# back end
tools/spinel-cs app.rb                   # -> ./app (runs on the .NET runtime)
tools/spinel-cs app.rb --aot -o app      # -> ./app, a native binary (libc + libm only)
tools/spinel-cs app.rb --run arg1 arg2   # build, then run
spinel --emit-cs app.rb -o app.cs        # just the C#
```

It needs the .NET SDK 8 or newer (`dotnet` on PATH, or `~/.dotnet/dotnet`).
NativeAOT also needs clang and zlib, as `dotnet publish -p:PublishAot=true` does.

## How it is put together

```
Ruby ── parse ── analyze ──┬── codegen*.c ── C ── cc ──────────────── native binary
       (unchanged)         │
                           └── csgen.c ──── C# ── dotnet build ──────── .NET assembly
                                                └─ dotnet publish AOT ── native binary
```

* `src/csgen.c` is the whole emitter. It reads the same in-memory model the
  C generator reads: `infer_type()` for each expression, `Scope` for each
  method (parameter and local types, the return type), `ClassInfo` for each
  class (fields and their types), and `call_target()` to resolve a call to
  the method it reaches. It is wired in as an analysis-only emit mode
  (`codegen_program` returns before any C is emitted), next to `--emit-rbs`.
* `lib/dotnet/SpinelRt.cs` is the runtime. .NET already provides most of what
  `lib/*.c` provides for the C output (GC, exceptions, generics, BigInteger,
  hash tables, closures), so this file only holds Ruby semantics: integer
  division and modulo that round toward −∞, Float#to_s formatting, truthiness,
  mutable byte-ish strings (`RStr`), insertion-ordered hashes (`RHash`),
  `sprintf`, and the dynamic helpers for values the analysis could not type.

### Type mapping

| Spinel type | C# |
|---|---|
| Integer (`TY_INT`) | `long`, with `CheckForOverflowUnderflow` (overflow raises, as Spinel's default `--int-overflow=raise`) |
| nilable Integer / Float (an "oint" slot) | `long?` / `double?`; `Rt.V()` unwraps where a number is required (nil raises NoMethodError) |
| Bignum (`TY_BIGINT`) | `System.Numerics.BigInteger` |
| Float | `double` |
| String | `RStr` (mutable, compared by content) |
| Symbol | `RSym` (interned) |
| typed Array (`int_array`, `obj_array` of a class, …) | `List<long>`, `List<R_Foo>`, … |
| typed Hash | `RHash<K,V>` (insertion-ordered) |
| a program class | a C# class `R_Name : RObject`, ivars as typed fields |
| a value the analysis widened (`TY_POLY`) | `object`, through `Rt.Send` and the per-class `Send` switch |
| a block | an inline loop for builtin iterators (`times`, `each`, `map`, `select`, …), a C# lambda (`RProc`) for a block passed to a user method that yields |

Ruby is expression-oriented and C# is not. An expression that needs
statements (an `if` used for its value, a `map` block) writes them ahead of
the statement that uses it and leaves its value in a temporary.

A `return` inside a block passed to a yielding method is a non-local return.
It is thrown as `RNonLocalReturn` and caught by the frame that wrote the block.
That is correct, but .NET exceptions are slow (see below).

Anything the back end does not cover is a compile-time diagnostic, never a
guess: `--emit-cs` exits 2 and lists the constructs it refused.

## Status

`tools/cs-bench.sh` runs every program in `benchmark/` through the back end
and compares its output with the `.expected` file (CRuby is the oracle):

* **71 / 74 produce identical output.**
* `bm_throw` is correct but slow: 2 M `return`s from a block become 2 M .NET
  exceptions (about 10–70 s). Spinel avoids this by inlining yielding methods
  into their call sites; the C# back end does not do that yet.
* Refused: `bm_io_wordcount` (File I/O), `bm_send_bmethod` (`define_method`),
  `bm_threaded_render` (Thread).

Not covered yet: file and IO objects, Thread/Fiber/Mutex, `define_method`
and other reflection, `begin/rescue/ensure`, Regexp, external Enumerators
(a builtin iterator called without a block raises NotImplementedError at
run time), Proc objects beyond blocks, `method_missing`, refinements, and
inlining of yielding methods.

Known approximations:

* `RStr` holds UTF-16 chars. Bytes from `Integer#chr`/`setbyte` above 127 are
  kept as lone surrogates (U+DC80+b) and written back out raw. Multibyte UTF-8
  text keeps working, but byte-level methods count chars, not bytes.
* A boxed Array read back with a different element type (a `List<long>` read
  as `List<object>`) is copied, not aliased.
* `String#<<` on a String held in an `object` slot goes through `Rt.Send`.

## Performance

`tools/cs-perf.sh`, one run each, on a shared and loaded 8-core box (Linux,
.NET 8), 71 benchmarks where all four ran. Geometric mean speedup over CRuby 4.0:

| | vs CRuby |
|---|---|
| Spinel → C | 19.4× |
| Spinel → C# → NativeAOT | 6.3× |
| Spinel → C# → .NET JIT (startup included) | 2.5× |

NativeAOT beats CRuby on 67 of 71 and is about 3× behind Spinel's C (geomean).
The gap is concentrated in a few places, none of them inherent to .NET:

* yielding methods are lambdas, not inlined (`bm_throw`, block-heavy code);
* `a[i]` always goes through `Rt.At`/`Rt.ASet` (negative index, growth) even
  where Spinel proves the index in range (`bm_loops_times` 10×);
* `RHash` deletion and RStr allocation per string literal (`bm_hash_delete`, `bm_gcbench`);
* JIT startup is ~0.15 s, so short benchmarks favour AOT.

## Tools

* `tools/cs-bench.sh [bench…]` sorts each benchmark into EMIT / BUILD / DIFF / PASS (logs in `/tmp/cs-bench`).
* `tools/cs-perf.sh [bench…]` gives wall-clock times for CRuby, Spinel C, .NET JIT and .NET NativeAOT as CSV.
* `SPINEL_CS_DEBUG=1 spinel --emit-cs …` dumps the classes and scopes the
  analysis produced and any statement the emitter dropped.
* `SPINEL_CS_FORCE=1` writes the C# even when constructs were refused.
