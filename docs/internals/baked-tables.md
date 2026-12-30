# Baked tables

A constant whose value is a table of numbers the compiler can work out is
written into the program as data. The Arrays of the table are made from that
data when the constant is assigned, in one runtime call, in place of the code
that would compute them element by element.

```ruby
TILE_LUT = [0x0, 0x4, 0x8, 0xc].map do |attr|
  (0..7).map do |j|
    (0...0x10000).map do |i|
      clr = i[15 - j] * 2 + i[7 - j]
      clr != 0 ? attr | clr : 0
    end
  end.transpose
end
```

This is optcarrot's tile table: four Arrays of 65,536 Arrays of 8 Integers.
Built at start it is 262,144 heap arrays, each a header, an array struct and
an element buffer, and the eight 65,536-element rows per attribute that
`transpose` reads and drops. Baked, the element buffers are 16 MB of the
program's file, which the system maps and reads page by page as the program
touches them (a 180-frame run touches about 3 MB), and the headers and array
structs are static storage. Peak memory of that run goes from 68.5 MB to
50.4 MB, at the same frame rate. The program file grows by the 16 MB.

## Which constants

`src/analyze_bake.c` (`an_bake_tables`) looks at every constant write that
runs at most once: one at the top level or directly in a class or module
body. The constant's slot must be an Integer array, a Float array, an array of
such rows, or a general Array, and the evaluator (below) must be able to
follow the whole expression. A table is left as written when

- the expression uses something the evaluator does not follow: a method of
  the program, a local or global of the code around it, a constant that is not
  an Integer or Float literal written once, a String, Symbol, Hash or object;
- computing it would raise (a division by zero, an Integer overflow) or needs
  the C library's arithmetic (`Math.sqrt`, `**` on Floats): the code as
  written raises, or rounds, where and how it always did;
- the program defines a core method the value was computed with
  (`Array#reverse`, `Integer#abs`, `Range#map`, ...);
- a Float in it is not finite;
- it holds no Integer or Float array at all (a general Array of numbers and
  `nil` is built on the heap either way);
- the form of one of its Arrays in the program is not known (next section);
- its elements take more than `--bake=N` bytes together with the tables
  before it (default 32M; `--bake=0` turns the pass off);
- the unit is an extension unit (`--ext-init`), or the target's Integer is
  not 64 bits.

`SPINEL_BAKE_TRACE=1` prints one line per candidate to stderr: baked, with the
number of arrays and bytes, or as written, with the reason and the line. Each
baked table is one decision of kind `bake-table` (`--decisions`,
`--decisions-log`, `spinel bisect`; see `tools/README.md`).

## The evaluator

`src/ct_table.c` lowers the expression to a small tree of operations and
interprets it (`tb_eval`). It follows Integer and Float arithmetic and
comparisons, bit operations, `Array.new`, array literals, ranges, the usual
block methods (`map`, `each`, `each_with_index`, `map.with_index`, `times`,
`upto`, `select`, `reject`, `flat_map`, `inject`, `sum`), `transpose`,
`flatten`, `zip`, `reverse`, `sort`, `rotate`, `take`, `drop`, `push`, `<<`,
`[]`, `[]=`, `freeze`, locals of the blocks, `if`, `unless`, `while` and the
conditional operator. Integer arithmetic is checked: an overflow stops the
evaluation, whatever `--int-overflow` mode the program has, since the three
modes differ exactly there.

It is bounded by a step budget and by a cell budget derived from `--bake`.
It records every core method it ran in place of the program (`TbRan`), and the
pass asks for each whether the program defines it.

## An Array has the form the program gives it

Generated code reads the elements of a general Array with the type it has
proved for them. For `G = [[1, 2].freeze, [3, 4].freeze].freeze` an element
read is `(sp_IntArray *)(sp_PolyArray_get(cst_G, i)).v.p`, with no test. So
every Array of a baked table must have exactly the form the code as written
would have built, not a form chosen for the data:

- in a typed slot (an Integer array, a Float array, an array of such rows)
  the slot's type decides;
- in a general Array, an Array has the form of the static type of the
  expression that made it. The evaluator notes, for every Array, each
  expression it was the value of (`tb_rep_seen`); two that disagree make the
  form unknown, and so does an Array the compiler turns into a general Array
  where it is boxed (`repr_array_box_lift`: a store of another kind of value
  reaches it through the box, such as an Integer pushed into a row of
  Floats);
- the columns `transpose` makes follow the runtime's rule: Integer arrays
  when every row is one, Float arrays likewise, general Arrays otherwise.

A table with an Array of unknown form is left as written.

## What is emitted

A baked constant write is printed in both forms, and the C compiler keeps
one:

```c
if (SP_STATIC_TABLES) {
  cst_K = (sp_PolyArray *)SP_STATIC_TAB_MAKE(sp_static_tab_a0, sp_static_tab_i0.v, sp_static_tab_r0, 1,
                                             NULL, NULL, NULL, 0, sp_static_tab_p0, 2, 0);
}
else {
  /* the statement as written */
}
```

`SP_STATIC_TABLES` (`lib/sp_array.h`) is 1 for a 64-bit little-endian target
with a double Float that is not a WebAssembly module, and 0 otherwise or
with `-DSP_NO_BAKE`. The C from `spinel -c` is also compiled for other
targets than the host (optcarrot's wasm build does), so the choice is made
where the C is compiled, not where it is written.

The data of table `k` is file-scope objects inside `#if SP_STATIC_TABLES`
(`src/codegen_bake.c`):

| Object | What it is |
|---|---|
| `sp_static_tab_i<k>` | the elements of all its Integer arrays, in a row |
| `sp_static_tab_a<k>` | one record per Integer array: a GC header and the array struct. Starts zeroed |
| `sp_static_tab_r<k>` | runs of `(count, length, frozen)`: that many records in a row of that length |
| `sp_static_tab_f<k>`, `_b<k>`, `_q<k>` | the same three for Float arrays; `_f` also holds the Floats of general Arrays |
| `sp_static_tab_p<k>` | the Arrays to build on the heap, each after the ones it holds (the words are `SP_STATIC_TAB_*` in `lib/sp_array.c`) |

The elements are a string of 32-bit characters, two to an element, low half
first, in a union with the array the program reads:

```c
union sp_static_tab_wi0 { uint_least32_t w[18]; sp_int v[9]; };
static union sp_static_tab_wi0 sp_static_tab_i0 = { U"\x3\0\x1\0\x4\0\x1\0\x5\0\x9\0\x2\0\x6\0" };
```

A C compiler builds a node for every number of an initializer list. For the
two million elements of the tile table, written as a list, gcc 13 takes 2.9 s
(5.7 s with `-flto`, compile and link) and clang 18 2.5 s; for the string
they take 1.9 s (2.3 s) and 0.2 s. A Float is written by its bits. This is
why the target must be little-endian.

Only the tables whose first form is in the finished program text get their
data: a statement that was printed and dropped leaves nothing behind. The
size of the data is given to the driver in a comment
(`/* SPINEL_BAKED_BYTES: n */`): the driver picks how to build the C by its
size, and data is not code to split or optimize.

## At run time

`sp_static_tab_make` (`lib/sp_array.c`) fills the records (data pointer,
length, capacity, frozen bits, and the guard byte that marks a static
object), builds the heap Arrays of the table's program, and returns the
table. Records hold no address in the file's image: a record with a pointer
in it would need a relocation, and the loader would then write every page of
them at start.

A baked array is an Array like any other: not frozen unless the program
froze it, stored into in place, grown, shifted, sorted. Three things differ,
all inside the typed array runtime:

- **Its first buffer is not the allocator's.** `sp_static_tarr_buf` copies
  the elements out on the first regrow in place of `realloc`. The record's
  header says which buffer it has: no finalizer while it is the program's
  data, the array's finalizer (never called, a static object is not swept)
  once it is a heap buffer. `rotate!` does not free it either.
- **Its header's size stays 0**, as every static object's does, and the
  bytes of a regrown buffer or a nil bitmap are not counted to it.
- **Forwarding needs a root.** A typed array that takes a value of another
  kind through a box is forwarded to a general Array, which the forwarding
  table's scan marks from the array's header. The collector returns at a
  static object's guard byte, so the general Arrays of baked arrays are kept
  on a list that `sp_gc_mark_static_fwd_hook` marks in every collection.

A table that is never touched again still costs its records (64 bytes an
array) and one box per array in the heap Arrays that hold them.

## Costs and limits

- The program file grows by 8 bytes an element. `--bake=N` bounds it.
- optcarrot builds in 8.9 s in place of 7.0 s: 0.5 s to compute the table,
  the rest the C compiler and the linker moving 16 MB.
- Strings, Symbols, Hashes and objects are not baked.
- The records are written at start (16 MB for the tile table). Records in
  the file would need the relocations described above.
- A runtime built with `-DSP_NO_BAKE` does not link a program built without
  it; the other way round is fine.
