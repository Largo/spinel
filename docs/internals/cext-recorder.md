# C extension recorder (step 4 of #7210)

The recorder executes an extension's `Init_*` during an explicitly requested
build step. It records definitions, not Ruby execution. This is a foundation
for the later compiler bridge: it does not yet make `require` load extensions.

```
ruby tools/cext-record.rb --name sample --init Init_sample \
  --output build/sample.json --declarations build/cext_sample.rb \
  --object-archive build/sample.a \
  test/cext/recorder/definitions.c
```

The output directories must exist. The tool needs a host Ruby, a native C11
compiler, `nm` and `ar`. `--cc` (or `CC`) chooses the compiler; repeat
`--cflag -Ipath`, `--cflag -DNAME=value` or `--cflag -UNAME` for include paths
and preprocessor settings. Arguments are passed directly, without a shell.
Other flags and native library imports are outside this initial subset.
`make cext-recorder` also builds the standalone `libspinel_cext_rec.a`.
Neither archive nor recorder sources enter the regular Spinel runtime.

## Build sequence

1. Preprocess each source with the restricted header and scan the resulting C
   tokens. This sees macro-expanded calls and adjacent string literals, and
   skips system/restricted-header declarations. Literal `rb_intern` names and
   literal `rb_funcall` argument counts form the future send-table inputs.
   `SYM2ID` of a Symbol the program made is a computed ID: a call through it is
   sent as Ruby sends a computed name (`recv.__send__(name, ...)`, over the
   methods the program defines), after the literal names.
   Computed `rb_intern` arguments/argument counts and taking these API function
   addresses refuse. This collects dispatch inputs; full ID-flow checking is
   part of the later send-table bridge.
2. Compile every C translation unit twice, both times with
   `-DSP_CEXT_RECORDER`: for the recorder, and with `-DSP_CEXT_INLINE` too for
   the archive ([cext-values.md](cext-values.md), "The two compiles"). Both are scanned as
   in step 1. Check the recorder object's external imports against the
   recorder's definitions, cross-unit extension definitions and a small list
   of deterministic memory/string helpers, and the archived object's against
   the same list and the extension runtime, which must be built first.
   Environment, files, clocks, dynamic loading, unknown Ruby/native APIs and
   inline assembly refuse.
   With `libs:` (a gem's build) Init may ask the clock and the machine
   (`LIBC_ANSWERED`: a clock that stands still, `sysconf`), and a constant made
   after that is declared with the type `object`, without its value.
   This conservative check also applies to unexecuted method bodies. Additional
   APIs/native dependencies must be deliberately integrated in later steps.
3. Link the recorder's objects with `libspinel_cext_rec.a` and a generated
   `Init_*` launcher. Run it in a child process, with a ten-second limit. Ruby execution
   (`rb_funcall`, `rb_const_get`, `rb_eval_string`, protection/exception APIs,
   error-state reads) refuses when reached during initialization. Such calls in
   registered method bodies are not executed by the recorder.
4. Only after success, publish JSON and optional generated Ruby declarations.
   A refused/crashed/timed-out initializer leaves existing artifacts intact.
   `--object-archive` keeps the objects compiled for the program. The
   recorder's objects, its archive and the launcher are removed on either
   outcome.

A source is C (`.c`), C++ (`.cc`, `.cxx`, `.cpp`) or assembly (`.S`, `.s`).
C++ is compiled by the C++ compiler of the C one (`g++-13` of `gcc-13`; `CXX`
names another) with the recipe's `cxxflags`, and its extension links the C++
runtime. `include/ruby/spinel_cxx.h` takes the callbacks C++ does not convert
to `VALUE (*)(...)`. The C++ runtime works in the recorder (static
constructors, containers, exceptions), except files, clocks, threads and
random sources. An extconf's sources are what its Makefile links (`OBJS`),
found on `VPATH` as make finds them. One that is missing and that the Makefile
has a rule for (`depend`) is made while configuring.

This executes opted-in native source, as building native source already does;
it is not a security sandbox for untrusted C. The import check is a restricted
API boundary, not a proof about arbitrary C or undefined behavior. The compiler
bridge must use the archive and the registration order the recorder left: the
two compiles take the same sources and flags, and differ only in the define
that selects the header's accessors (`SP_CEXT_INLINE`), which a source must
not test. An `Init_*` that registers other functions or constants in the program
than it did for the recorder, by number or by name, raises. Ordinary builds
never invoke this tool.

## Manifest version 1

The top-level fields are `version`, `extension`, `init`, `definitions`,
`literal_ids` and `funcall_arities`. Definition events preserve execution
order. No temporary paths, timestamps, pointer addresses or platform ABI names
are stored. Function references are zero-based registration slots, including
allocator registrations. Module functions produce a private instance-method
registration and a public singleton-method registration.

Supported events:

| Kind | Fields in addition to `kind` and qualified `owner` |
| --- | --- |
| class | `name`, `path`, `superclass` |
| module | `name`, `path` |
| method | `name`, `scope`, `visibility` (public, private, protected), `arity`, `function` |
| allocator | `function` |
| constant | `name`, `value` |
| alias | `name`, `original` |
| attribute | `name`, `read`, `write` |
| include / extend | `module` |
| undef_method | `name` |
| undef_allocator | (none) |

Constant values have `type` equal to integer, boolean, nil, symbol, reference
(a qualified class/module name), or string. Strings store arbitrary bytes as
`hex`, an `object` identity slot and `frozen`; their encoding is ASCII-8BIT.
Freeze strings before publishing them as constants. Freezing an already
published mutable string refuses, since its earlier event would otherwise
have stale state. Class/module names are restricted to ASCII constant names; other metadata
names are ASCII, and scanned IDs are printable ASCII.
Reopening the same class/module preserves identity; a kind or superclass
mismatch refuses. Redefining known builtin classes/modules, or defining through
a constant alias or a non-class/module constant, also refuses in this subset. Unsupported constant values and object-layout access refuse.

`__cext_extension`, `__cext_class`, `__cext_module`, `__cext_method`, and the
corresponding event declarations carry these facts as literal Ruby arguments.
`__cext_constant` arguments are owner, name, value type, payload, optional
string identity and optional frozen flag; a string payload is hex. Separate
`__cext_literal_id` / `__cext_funcall_arity` declarations carry scan inputs.
These are a versioned compiler input contract, not executable Ruby APIs. The
next PR adds their consumption and real Ruby-to-C dispatch. There is no automatic
`spin build`/`spin.toml` integration in this stage; that belongs to package building.

## Checks

`make cext-recorder-test` checks deterministic artifacts, macro/loop definitions,
reopening, binary strings/identity, argument scanning, multi-source helpers,
and explicit refusals while preserving artifacts. It is also part of `make test`.
`make cext-recorder-oracle` builds the same fixture as a real CRuby extension
and compares class hierarchy, methods/visibility/arity, constants/encoding,
aliases, attributes, include/extend and shared string identity.

## Later steps, in the same recorder and bridge

Added for sqlite3 and racc/cparse (#7210's closing conditions):

- **Hidden instance variables.** `rb_iv_get` / `rb_iv_set` of a literal name
  without the `@` (`"status"`, or `"-instances"` for an ivar no Ruby
  code reaches), and `rb_ivar_defined(obj, rb_intern("-name"))`, are
  accepted by the scanner and need no stub: the bridge keeps the value in a
  table of the object's own beside its Ruby ivars (sp_ivtbl_hidden_put),
  which `instance_variables`, `instance_variable_get` and `inspect` do not
  see; the collector marks it while the object lives.
- **Spread sends.** `rb_apply(recv, id, array)`, and `rb_funcallv` /
  `rb_funcall2` whose count the extension computes, set `spread_sends` in
  the manifest: every literal name then has a stub of kind 6
  (`r.name(*a0, &block)`), which the dispatch also takes for a literal
  name's send with a count no stub has; with `computed_ids` as well, a stub
  of kind 7 (`r.__send__(name, *a0, &block)`) answers a computed name.
  With keywords in the last argument (`rb_funcallv_kw`) it is the stub of kind
  8 declared for 0 arguments (`r.name(*a0, **a1)`).
- **`Class.new` during Init.** sqlite3's aggregator wraps its instances in
  two classes made with `rb_funcall(rb_cClass, rb_intern("new"), 0)`. The
  recorder records each as a class named `SpinelCextAnonymous_<ext>_<n>`,
  in the order of the calls, and the bridge names them the same way;
  `rb_gc_register_mark_object` is a registered root.
- **String constants of the program in Init.** `Check_Type(v, T_STRING)`,
  `RSTRING_PTR`, `RSTRING_LEN` and `StringValue` of what `rb_const_get`
  answered are allowed: the recorder does not know the text and gives an empty
  String, the program's Init reads the real one, and the names it binds are
  compared with the recorded ones. The user and group IDs, `umask`, `sysconf`
  and `snprintf` are allowed beside the memory and string helpers.
- **Builtin classes C names.** `__cext_class_value("Time")`: the extension's
  own C, or an API function it calls, names the class, so a send from C can
  have it as its receiver (a program that never writes the name has no arm for
  it). The stubs' calls are split over those classes too.
  `__cext_data_class(path)` names a class of plain `rb_define_class` whose
  instances Init or a method wraps a C pointer in.
- **Which names an `ID` holds.** The scanner follows the variables of the C
  that hold one, by their name. A variable that only `rb_intern("...")` fills
  sends its own names. One that code elsewhere may fill (a parameter, a struct
  member, an array element, one whose address is taken) is open: its calls get
  a stub for every open name. Open names are those of open variables, those a
  variable passes on to other code or an assignment hands on as its value, and
  those no variable holds. An Enumerator of a Symbol in a VALUE sends any name
  the C makes a Symbol of. A call that has no stub all the same raises
  NotImplementedError with the method's name.
- **Arity.** `rb_obj_method_arity` and `rb_mod_method_arity` run Ruby code by
  a stub of kind 10 (`r.method(a0).arity`), which would need every method of
  the program. The manifest lists the names the C asks for (`arity_names`), and
  the stub gets them as a fourth argument: the code that stands for the key,
  `case a0 when :each then r.method(:each).arity ...`. A name not listed raises
  NotImplementedError.
- **Operators by their character.** `rb_funcall(a, '+', 1, b)`: CRuby's ID of a
  one-character operator is the character, so a program with an extension keeps
  those places of its Symbol table for them.
- **Names of its own.** CRuby loads each `.so` for itself, so two extensions
  may define a function of one name (commonmarker's and redcarpet's
  `houdini_escape_href`), and one may define a function of the API (a stand-in
  for an older Ruby) or of the runtime. The objects of an extension are joined
  into one (`cc -r`), with the members of the static libraries among its
  `libs` that it uses, and every global name but `Init_<extension>` becomes
  `<extension>_own_NAME` in the symbol table (`own_objects`,
  `rename_symbols`), a C++ template's as well. The program reaches the C by
  the functions `Init_*` registers, so it needs no other name. In one object
  also those units are linked that no other one calls: a static constructor
  that registers its unit, and a source with a `main` of its own. The recorder
  runs objects joined the same way. A linker without `-r` leaves separate
  objects, renamed as well, with a warning: units nothing calls are then left
  out.
- **`_GLOBAL_OFFSET_TABLE_`** is the linker's, named by PIE code for a
  global another unit of the extension defines; the import check ignores it.
- **A bundled package's extension.** `packages/<p>/spin.toml` with a
  `[cext.*]` recipe is built by `make` (bin/spinel-cext-build --bundle):
  the archives go to `packages/<p>/build/cext/`, and the declarations
  beside the package's Ruby as `<p>/<require>.rb`, where the compiler's
  package tier finds them, ending in `__cext_link(<archive>, <libs>)`,
  which the compiler takes as a `native_obj` (the driver and RUN_ONE_TEST
  link it, the `_mt` variant for a threaded program) and `-l` flags.
  sqlite3 is built where libsqlite3 is (`SQLITE3_AVAILABLE`), racc's
  cparse always.
- **Exceptions of the program's classes** made in C (`rb_exc_new2` of a
  class `rb_path2class` found) count as instantiated, so their ivars have
  their slots; `rb_errinfo()` answers nil where Ruby calls a C method, as
  CRuby's does once a rescue is done.
- **Integers Init computes with** keep their value in the recorder; the
  answer of `Random.new_seed` there is one fixed seed, which goes into C's
  own state alone.
- **Constants and class variables of a computed name or class.**
  `rb_const_defined(_at)` has a stub of kind 15 (`r.const_defined?(name)`);
  it and `rb_const_get` look the name up at run time in the table of the
  program's constants (`lib/sp_constget.c`), as those calls do in Ruby code on
  a class only the run gives. Where C spells out every name it asks for, the
  table holds the constants of those names alone. `rb_cvar_get` / `_set` /
  `_defined` are lowered to a branch per class of the program
  (lower_cvar_stub), as the compiler answers these for a class it knows.
  `CLASS_OF(klass)` is the singleton class, whose class variables are its
  class's.
- **`prepend`.** `rb_prepend_module` during Init is `__cext_prepend(owner,
  module)`; outside Init it raises.
- **`require 'x.so'`** names an extension alone: the builder writes the
  declarations as `x.so.rb`, and a `require 'x'` takes an `x.rb` of any `-I`
  root ahead of them.
- **`rb_require`** in Init is a `require` line ahead of the extension, whose
  Init may read what the file defines; one with no definition after it is
  the last line, as its file may replace methods the C defined.
