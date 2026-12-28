# C extension values and calls

How a compiled program calls a C extension method, and what a `VALUE` is
while C holds it. The code is `lib/sp_cext.h` (the inline half),
`lib/sp_cext.c` (conversion, arena, collector hooks), the `__cext_invoke` arm
of `emit_cext_call` in `src/codegen_call.c`, `include/ruby.h`, and
`include/ruby/spinel_direct.h` (the encoding, and what an extension reads for
itself).

## What a VALUE is

On a 64-bit little-endian target (`SP_CEXT_DIRECT`, `lib/sp_cext.h`):

| Ruby value | VALUE |
|---|---|
| `nil`, `true`, `false`, a Symbol, an Integer in fixnum range | the immediate CRuby uses |
| a Float in flonum range | the immediate CRuby uses: `(v & 3) == 2` |
| a class known by its id | an immediate: `(uint32_t)cls_id << 8 \| 0x1c` |
| any object with a GC header (String, Array, Hash, a program object, a TypedData object, a big Integer, ...) | the object's own address |
| the rest: a Regexp, a foreign pointer, an `Enumerator::Yielder` (its generator's Fiber under a second class), a class known only by name, an Integer past the fixnum range, a Float past the flonum range | a canonical handle, with bit 63 set |

An object's tag and class id are not in the pointer. They are stamped into
the low three bytes of the `guard` word of the `sp_gc_hdr` in front of the
object (`sp_cext_stamp_word`): four bits for the kind (object or big Integer)
and a signed 20-bit class id. The top byte of that word is the marker byte
the collector reads as `p[-1]`; the stamp never touches it. The stamp is
written when the value first crosses to C, and `sp_cext_rbval` reads it to
build the two-word `sp_RbVal` back. A class id that does not fit takes a
handle.

Nothing moves in this collector, so the address is stable for the object's
life. Two conversions of one object give the same VALUE, so C may compare
VALUEs with `==` as it does under CRuby. A class or an Encoding has one VALUE
too, whichever form the runtime holds it in: a builtin class carried by name
crosses as its id, and what has only a name is keyed by the characters.

Other targets (32-bit, big-endian) and a build with `-DSP_CEXT_NO_DIRECT`
keep the canonical handle table for every non-immediate value. The same
generated C and the same extension source build either way.

## Who keeps a VALUE alive

The collector is precise and does not scan the C stack.

- **An argument and the receiver are lent.** Nothing is pinned for them
  (`sp_cext_value_borrowed`). The call copies the receiver, the arguments and
  the block into a GC frame of its own when one of them is something the
  collector traces; a class method given only Integers, Floats, Symbols, `nil`,
  `true` and `false` and no block has no frame. A Ruby method does not root
  `self`; the call must, because the block C yields to may drop the last
  reference to it (`@parser = nil` inside `@parser.each_line { }`). The stub's
  parameters are not rooted themselves (`cext_fixed_call`): rooting takes their
  address, which would keep them in memory through the call. They are where
  something can collect before the frame is made: the stub polls finalizers or
  signals at its entry, or the box of its receiver is allocated (a Range).
- **A VALUE C acquires inside a call** (`rb_str_new`, `rb_ary_entry`, the
  result of `rb_funcall`, ...) is pushed on the context's arena block
  (`sp_cext_arena_blk`) and stays there until the call that acquired it
  returns. Every block is in a registry the collector walks
  (`sp_cext_mark_roots`). A fiber or thread carries its own block, and its
  context gives it back when it ends. Leaving the body of `rb_protect`,
  `rb_ensure` or `rb_catch` pops nothing (`SP_CEXT_KEEP_PINS`): the body may
  have stored what it made in a struct of the caller's frame.
- **Anything C keeps longer** needs what CRuby asks for: a `dmark` function
  on the TypedData object that holds it, or `rb_gc_register_address`.
- A handle is weak: its table entry goes when nothing pins or marks it. One
  that names no collected object (a Regexp, a Float past the flonum range) is
  freed by a full collection only, once it was marked: a minor one does not
  visit an old holder that is write-barrier-protected.

`RB_GC_GUARD` stays a no-op: a VALUE in a C local is covered by the arena,
not by the stack.

C also passes words that are no VALUE through the runtime: the address of a
memo struct as the data of `rb_block_call`, or as the result of a protected
body. These go back as they came. Nothing at such an address is read, so
whether it is an object (a block that outlives its call has to keep its data
alive) is decided by the address alone (`sp_cext_foreign_p`,
`sp_gc_mark_maybe`).

## The call

For a method of fixed arity the stub's body is, in place:

```c
({ SP_GC_SAVE(); struct { sp_gc_frame_hdr h; sp_RbVal v[2]; } cl;
   if (block || sp_cext_traced_p(a0)) { /* cl = {block, a0} */ SP_GC_ROOT_FRAME(cl); }
   sp_cext_call cx; sp_cext_call_enter(&_sp_cext_0, &cx, block);
   VALUE r = ((VALUE (*)(VALUE, VALUE))_sp_cext_fns_0[9])(
       sp_cext_value_borrowed(self), sp_cext_value_borrowed(a0));
   sp_RbVal v = sp_cext_rbval_fast(r); sp_cext_call_leave(&cx); v; })
```

`sp_cext_call_enter` takes the extension lock in a threaded program, clears
a finished rescue's `rb_errinfo()`, records the arena position and installs
the block. `sp_cext_call_leave` puts both back; when the call pinned nothing
it does not call into the runtime at all.

There is no exception frame around the call. A `rb_raise`, a `throw`, a
`break` or a proc's `return` out of a yielded block leaves the C function by
`longjmp`, and the stub's exit never runs. So everything a jump can land on
carries a checkpoint, taken where it was armed and put back before the jump
lands:

| Landing | Armed in | Checkpoint |
|---|---|---|
| `rescue`, `ensure` | `sp_exc_check_depth` | `sp_exc_cextmark[]` |
| `catch` | `sp_catch_check_depth` | `sp_catch_cextmark[]` |
| `break` scope | `sp_brk_push` | `sp_brk_cextmark[]` |
| a proc's home method | `sp_proc_home_cext` | `sp_proc_home.cext_mark` |
| the end of the program | `sp_exc_at_exit` | the empty one |

The checkpoint (`sp_cext_arena_mark`) holds the arena position and depth, the
current block and the extension lock's depth, so the landing restores all of
what the stub's exit would have. Taking one is four loads
(`sp_cext_arena_now`); putting one back when nothing was left behind is four
compares (`sp_cext_arena_back`). A new kind of landing needs the same pair:
`test/cext/compiler/block_exits.rb` and `test/cext/threads/exits.rb` fail
without it.

A `break`, `throw` or `return` that lands in `rb_protect` is no exception:
`rb_protect` sets the state to 7 (CRuby's `TAG_THROW`), leaves `rb_errinfo()`
alone and sets the unwind aside, and `rb_jump_tag` sends it on. `rb_ensure`
runs its cleanup in between; the `rb_rescue` functions pass it by.

The checkpoint belongs to one thread or fiber, so the lock's depth is saved and
loaded with the rest of a context (`sp_cext_arena_context`). Ruby code that C
calls with the lock held, such as a `to_int`, may wait, and its worker then runs
other threads: what they take and give back is counted from their own depth.

A method of arity -1 or -2, a call by name and an allocator go through
`sp_cext_invoke` and `sp_cext_allocate` in `lib/sp_cext_bridge.c`, which
follow the same rules without a frame of their own.

## Back into Ruby

`rb_yield` and `rb_funcall` arm no exception frame either, in a program without
threads: what leaves Ruby goes over the C frames to its landing. With threads
the frame stays (`call_ruby_unlocked`), for Ruby runs without the extension
lock, which has to be taken again before C goes on. The interpreter has its
own path (`sp_cext_live`).

Without the frame a recursion through C goes as deep as the stack is, 36,000
levels of `rb_yield` and a block, where the fixed stack of exception frames
ended it after 1,022.

`rb_funcall` goes by name through one generated function
(`emit_cext_dispatch`). It switches on a hash of the name's length and three of
its letters, then compares: the number of names an extension sends does not
matter.

How many values C yields is known as the block runs only. A Ruby block and a
lambda take them by their own parameters. A Symbol has none, so for a call that
may reach a C extension's method (`block_count_open`) `&:m`, `&sym` and a boxed
value that may be a Symbol become a lambda that sends the name with the second
value and those after it as arguments (`sym_values_lambda`): `&:succ` over one
value takes 14.6 ns, `&:+` over two 16.8 (CRuby 24). A Hash yielded last is a
value and not keywords (`sp_cext_yield_last`).

A Method object that may reach C can be called with a value of any kind there,
so the method it is made of takes boxed parameters (`open_method_object_params`).
That costs: a loop over an Array's elements in such a method took 1.0 s for
0.04. So it is done only where the object may leave Ruby's sight, as an
argument, a block of a C method, or an element or instance variable. One that is
only called, asked for its arity or given to a builtin's iterator leaves the
method's types alone.

## The two compiles

`tools/cext-record.rb` compiles each C source twice.

- For the recorder, which runs `Init_*` at build time. Its VALUEs are the
  recorder's own, so every accessor is a call. This object is thrown away.
- With `-DSP_CEXT_INLINE`, for the archive the program links. Here `ruby.h`
  includes `ruby/spinel_direct.h`, whose accessors take the common
  representation where they stand and call the bridge function they replace
  for anything else. What they answer, raise and keep alive is that
  function's for every input.

Both are scanned for the names and argument counts C sends, and the archived
object's imports are checked against what the runtime's extension layer
defines. Assembly sources are compiled once.

| Inline | Taken in place for | Otherwise |
|---|---|---|
| `NUM2LONG`, `NUM2INT`, `NUM2UINT`, `NUM2LL`, `NUM2ULONG`, `NUM2ULL`, `NUM2SIZET` | a Fixnum in the C type's range | `rb_num2long`, ... |
| `LONG2NUM`, `INT2NUM`, `UINT2NUM`, `LL2NUM`, `ULONG2NUM`, `ULL2NUM`, `SIZET2NUM` | a number in the Fixnum range | `rb_ll2inum`, `rb_ull2inum` |
| `NUM2DBL` | a flonum, a Fixnum | `rb_num2dbl` |
| `DBL2NUM`, `rb_float_new` | a double a flonum holds | `rb_float_new` |
| `RSTRING_PTR`, `StringValuePtr` | a String | `sp_cext_string_ptr` |
| `RSTRING_LEN` | a String whose bytes have a header with their length | `sp_cext_string_len` |
| `RARRAY_LEN` | an Array | `sp_cext_array_len` |
| `rb_ary_entry`, `RARRAY_AREF` | an element that is an immediate, an index out of range | `rb_ary_entry` |
| `rb_type`, `TYPE`, `RB_TYPE_P`, `Check_Type` | an immediate, a String, an Array, a Hash, a big Integer | `rb_type`, `rb_check_type` |
| `rb_obj_class`, `CLASS_OF`, `rb_class_of` | a Fixnum, a flonum or a Symbol, after the first time | `rb_obj_class` |
| `DATA_PTR`, `RTYPEDDATA_TYPE` | an object of a class known to carry data | `sp_cext_data_ptr`, `sp_cext_data_type` |
| `TypedData_Get_Struct`, `rb_check_typeddata` | the same, when its type is the one asked for | `rb_check_typeddata` |

`rb_ary_entry` stays a call in an extension that writes through `RARRAY_PTR`
("RARRAY_PTR" below).

An Array element that is an object stays a call: C may take it out of the
Array and go on using it, so it has to be pinned in the arena, and the arena
belongs to the thread. No inline accessor reads thread-local state, so they
are the same in the plain and the threaded runtime.

The accessors know the layout as constants and small structs in
`spinel_direct.h`. `lib/sp_cext.c` asserts each against the runtime's own
types, so a layout that moves fails the runtime's build. The runtime defines
the symbol `sp_cext_direct_abi_N`, and an object with inline accessors reads
it in a constructor, which `--gc-sections` keeps: an object compiled for
another layout, or for direct values when the runtime has none
(`-DSP_CEXT_NO_DIRECT`), does not link. A change to the layout takes the next
N. The recorder reads which one the runtime has, and compiles without the
accessors for a runtime that defines none.

A method is bound to its C function by the order in which `Init_*` registers
them, so both compiles have to register the same. Both see
`-DSP_CEXT_RECORDER`; a source must not test `SP_CEXT_INLINE`. An `Init_*`
that defines another number of methods or constants in the program than it did
for the recorder raises.

Two tables are filled in by the bridge while the program runs, under the
extension lock: the class of a Fixnum, a flonum and a Symbol
(`sp_cext_immediate_class`), and the class ids whose objects start with
`sp_cext_data` (`sp_cext_data_classes`, by the id's low six bits). Both rest
on the class ids being fixed for the whole run, as a compiled program's are.
A host that assigns ids while it runs, or that keeps an object's data
somewhere other than at its start, must answer `rb_obj_class` and
`data_object` before the lines that record. Fluxpinel is such a host. `xpin
ext` compiles the sources of a gem with `-DSP_CEXT_INLINE` as well, but there
(`SP_CEXT_DYNAMIC`) the class and data accessors stay calls, and so does
`StringValuePtr`, which converts through `to_str`. Its `mkmf` leaves the define
out of the checks an `extconf.rb` runs: a program of a check has no runtime to
define the layout's symbol.

An extension that declares, takes the address of or redefines one of the
inlined functions still compiles; through a pointer it calls the bridge or the
inline copy, which answer alike.

### RARRAY_PTR

An Array holds `sp_RbVal`s, or numbers, so `RARRAY_PTR` answers a buffer of
VALUEs (`sp_cext_array_view`, `lib/sp_cext.c`). The running C call has one for
each Array it asked for, until the call is left, and the macro in a loop
answers the same one. It is filled again only if something ran since that may
have changed the Array: Ruby code, another thread, a function of the API.
`sp_cext_views_sync` stands at those places and costs one test while no buffer
is open.

A buffer that C may write to has a second one beside it with what the Array
held last. Whatever differs is stored in the Array at the same places, and
when the call returns or an exception leaves it. That compares the whole
buffer at each call into Ruby, so it is done only where C may write: the
recorder follows each use of the macro in the preprocessed source
(`ArrayPointers`), and `-DSP_CEXT_ARRAY_WRITES(line)` names the lines whose
pointer is written through, or goes where the recorder does not follow it.

## Cost

x86-64, gcc 13, a micro-extension, 20 million calls, ns per call, the best of
five runs. The first column is the argument Array, the `setjmp` frame and the
handle table, measured in an earlier run. The second is direct values with
every accessor a call.

| call | handles | direct values | now | CRuby 4.0.6 |
|---|---|---|---|---|
| empty method | 51.3 | 3.4 | 2.4 | 18.1 |
| `add(Integer, Integer)` | 66.5 | 10.9 | 2.9 | 19.8 |
| `fadd(Float, Float)` | 168.1 | 21.4 | 6.4 | 22.5 |
| `slen(String)` | 76.9 | 9.7 | 5.1 | 21.1 |
| `sbyte(String, Integer)` | 86.1 | 14.3 | 5.0 | 24.2 |
| `asum(Array)`, per element | 10.6 | 5.3 | 2.1 | 3.2 |

The methods of a TypedData object, whose receiver the call keeps in its frame:

| call | now | CRuby 4.0.6 |
|---|---|---|
| `point.name`, a VALUE of the struct | 5.0 | 23.2 |
| `point.bump(Integer)` | 5.3 | 21.6 |
| `point.x`, a double, added up | 11.2 | 21.7 |
| `point.dot(point)`, added up | 12.4 | 24.3 |
| `point.each { }`, two `rb_yield` | 54.9 | 79.3 |
| `Point.new(Float, Float, String)` | 63.3 | 124.7 |

The other direction, per call from C (CRuby 4.0.6 in the last column):

| call | with a frame | now | CRuby 4.0.6 |
|---|---|---|---|
| `rb_yield(Integer)`, the block adds it up | 27.1 | 15.5 | 25.5 |
| `rb_yield_values(2, ...)`, the block adds the two | 29.6 | 13.5 | 23.4 |
| `rb_yield(String)`, the block adds its size | 36.6 | 25.5 | 30.1 |
| `rb_funcall(object, name, 1, Integer)` | 33.7 | 21.4 | 30.7 |
| the same with 63 names in the extension, no argument | 93.0 | 30.9 | 32.6 |

The same empty C function called through a pointer from a C loop takes 1.05 ns
there, and `add` 1.3 ns, or 1.5 ns when each result is the next argument. An
empty call from Ruby adds the loop's own signal check, the test of the result,
and the bookkeeping: the errinfo and init checks, the arena position, the
depth, the block and the root count. In the table the result of `add` is the
next call's argument, so the loop waits for the value to go through the
caller's variable in memory, the encoding, the C function and the decoding;
`fadd` waits for the flonum shifts and the addition as well.

That variable is why two helpers copy a value the way they do. The result's tag
and class id are written as one word (`sp_cext_rbval_word`), for the next call
reads them as one, and `sp_cext_traced` copies an argument in two halves: a load
that covers two stores waits until both have left the core. The two together
took 7 ns off the chained `add`. `sp_cext_value_borrowed` is always inline: left
to the compiler, each argument of a larger program was a call of its own.

## For extension authors

- Do not keep a VALUE in a C global or a heap struct without marking it.
  This was already the rule; with direct pointers a stale VALUE is a stale
  pointer.
- `DATA_PTR(object) = pointer` does not compile: `DATA_PTR` answers the
  pointer, it is not a field.
- `SPECIAL_CONST_P` is true for a flonum and false for a class, as under
  CRuby.
