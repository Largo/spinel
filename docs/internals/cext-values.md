# C extension values and calls

How a compiled program calls a C extension method, and what a `VALUE` is
while C holds it. The code is `lib/sp_cext.h` (the inline half),
`lib/sp_cext.c` (conversion, arena, collector hooks), the `__cext_invoke` arm
of `emit_cext_call` in `src/codegen_call.c`, and `include/ruby.h`.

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

- **An argument and the receiver are lent.** The compiled stub roots its
  parameters and its receiver in its own GC frame for the length of the call,
  so nothing is pinned for them (`sp_cext_value_borrowed`). A Ruby method does
  not root `self`; the stub must, because the block C yields to may drop the
  last reference to it (`@parser = nil` inside `@parser.each_line { }`).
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
({ sp_cext_call cx; sp_cext_call_enter(&_sp_cext_0, &cx, block);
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

The checkpoint belongs to one thread or fiber, so the lock's depth is saved and
loaded with the rest of a context (`sp_cext_arena_context`). Ruby code that C
calls with the lock held, such as a `to_int`, may wait, and its worker then runs
other threads: what they take and give back is counted from their own depth.

A method of arity -1 or -2, a call by name and an allocator go through
`sp_cext_invoke` and `sp_cext_allocate` in `lib/sp_cext_bridge.c`, which
follow the same rules without a frame of their own.

## Cost

x86-64, gcc 13, a micro-extension, 20 million calls, ns per call. "Before"
is the argument Array, the `setjmp` frame and the handle table.

| call | before | now |
|---|---|---|
| empty method | 51.3 | 4.3 |
| `add(Integer, Integer)` | 66.5 | 12.2 |
| `fadd(Float, Float)` | 168.1 | 26.8 |
| `slen(String)` | 76.9 | 11.9 |
| `sbyte(String, Integer)` | 86.1 | 17.6 |
| `asum(Array)`, per element | 10.6 | 6.7 |

What is left is inside the C function: `NUM2LONG`, `RSTRING_LEN`,
`rb_ary_entry` and the like are calls into `lib/sp_cext_bridge.c`. The same
C called as a plain function takes about 1 ns.

## For extension authors

- Do not keep a VALUE in a C global or a heap struct without marking it.
  This was already the rule; with direct pointers a stale VALUE is a stale
  pointer.
- `SPECIAL_CONST_P` is true for a flonum and false for a class, as under
  CRuby.
