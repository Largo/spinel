# Side table of nodes

The walker keeps one record next to each prism node, in a side table. A
record holds what the walker finds once and uses again at each run of
the node: the shape of the arguments of a call, and the caches of a call
and of an instance variable. This is measure 1 of
[design.md](design.md), section 3.3.8. The prism tree stays as it is.

## 1. Background

Fluxpinel runs a Ruby script on its own, and mame/optcarrot (an NES
emulator, a common benchmark of Ruby) is the target program. The target
of speed is the CRuby interpreter with no JIT.

Most of the cost of the walker is work that each run of a node does
again: the shape of the arguments, the lookup of the method, the slot of
an instance variable. For one node, these answers are almost always the
same. A record of the node keeps them.

A new tree of the walker, translated from the prism AST, could keep the
same fields. But it needs a rewrite of most of the walker:

- `walk.c` names a prism node struct (`pm_*_node_t *`) in about 200
  places, and `fx_eval` has about 170 cases.
- `FxMethod.def`, `FxBlock.node`, `defined?`, the prelude and the console
  keep prism nodes too.

The side table moves one node kind at a time, and the oracle checks each
step.

### 1.1 Speed

The table gives these numbers, 30 frames of optcarrot and fib(32). The
counts are the user instructions of `perf stat`.

| Measurement | No records | Ivar records | Ivar and call records |
|---|---|---|---|
| optcarrot, instructions | 58.62G | 53.36G | 51.76G |
| optcarrot, fps | 8.8 | 10.1 | 10.7 |
| fib(32), instructions | 16.23G | 16.22G | 15.15G |

CRuby 4.0.9 runs optcarrot at 41 to 56 fps, and fib(32) in 0.22 s.
Fluxpinel takes about 1.0 s for fib(32).

## 2. The table

Each prism node gets one record (`FxSide`):

- A prism node has a `node_id`. `PM_NODE_INIT` gives each node the next
  number (`++parser->node_id`).
- `pm_parser_init` sets `parser.node_id` to 0. Thus `fx_parse_in`
  (`src/load.c`) writes the next number of a global count after
  `pm_parser_init` and before `pm_parse`. After the parse, it reads
  `parser.node_id` back as the next number of the count. Thus the numbers
  of two parses never overlap.
- After the parse, `fx_parse_in` makes sure that `root->node_id` is in
  the expected range. The write to `parser.node_id` depends on an internal
  struct of prism, and this check finds a break of that dependency after
  an update of prism.
- Only `fx_parse_in` makes a tree that the walker evaluates.
  `fx_session_state` (`src/console.c`) also parses, but only to see if the
  input is complete. It discards that tree, so the table does not see it.

The table is a list of chunks (`L.side`). Each chunk holds 32 records:

- `fx_side(n)` selects the chunk with `id >> 5`, and the record in the
  chunk with `id & 31`.
- A chunk is made at the first use of one of its records
  (`fx_side_chunk`). Most methods of a large program never run, so their
  nodes cost a pointer for each 32.
- The list grows after each parse. A chunk never moves, so
  an `FxSide*` stays valid across `eval` and `require`.
- A `node_id` out of the table is a bug. `fx_side(n)` and the check after
  the parse call `fx_side_broken`, which writes a message and ends the
  process (`_exit(2)`), as the other fatal checks of the walker do.

A record is a union of small structs, one for each node kind. A chunk has
a record for each of its nodes, also for a node that needs none (a literal
or `statements`). Only
the case of the walker for a kind reads or writes the field of that kind,
so the case makes sure of the kind.

### 2.1 Defs without a tree

The trees themselves are most of the memory of a large program. After the
parse of a required file, and before it runs, `fx_defs_drop` (`src/load.c`)
frees the body of each def. `fx_def_body(d)` answers the body, and at the
first use parses the def alone again, in its place in the source text, so
the locations stay the same. The nodes get new ids. The def keeps its body
in these cases:

- It has no `end` (`def x = 1`), or its `end` is not the first word of its
  line and the def has a `<<`: the text of a heredoc could be behind it.
- Its receiver is in parentheses: a `next` in there needs the block around
  the def.
- It holds a flip-flop, whose number counts those of the file, or a
  constant under `shareable_constant_value`.

### 2.2 The code of a file that ran

The top level of a required file and its class bodies run once. When the
file has run, `fx_ran_drop` (`src/load.c`) frees their nodes, and the
chunks of the side table that have no other node. These stay:

- Each def, and each block or lambda that a Proc has: `fx_block_proc`
  marks its node (`FX_BLOCK_KEPT`), and it can run at any time.
- The node of a class, a module or a block, with no children: it has the
  list of the local variables, which a frame that a Proc or a Binding
  keeps still names.
- The whole tree of a file that holds a flip-flop, that raised, or where a
  NameError was raised: the mark under its source reads the statement.

So a struct that lives longer than the call must not keep a node, unless
it is a def or the block of a Proc. A place in the source is a pointer to
its bytes (`FxConst.at`, `fx_source_at`, `fx_line_at`), as a text keeps its
addresses. To read the bytes, call `fx_text_need` first (section 2.3).
A cache by node goes into the side table and not into a table by address.
The main script, a `load`, an `eval` and the prelude keep their trees.

Discourse with its 48 plugins takes 660 MB after the boot. It took 805 MB
when only the larger defs were dropped, and 1000 MB before that.

### 2.3 The text of a source

What a source has beside its tree is in `src/text.c`. The parser of prism is
gone after the parse, with its comments and messages: `FxSource` keeps the
few fields that are read later.

- **The addresses.** A node has the address of its bytes. So the texts lie in
  areas of address space of their own, each file on whole pages, and an
  address is never used again. The start of an area has the source of each
  page (`fx_source_at`).
- **The bytes.** When a file has run, only its defs and the blocks that Procs
  have can be parsed again, or be in the mark under an error. `fx_text_keep`
  sets the other bytes to zero, but keeps whole lines. The rest goes into a
  short form (`fx_text_pack`: LZ77, about a third), and the pages go back to
  the system.
- **A read.** `fx_text_need(s)` puts the bytes of `s` back in their place.
  They stay there until the next call at least, and the 256 KB used last stay
  longer. The bytes are those of the load: the file on the disk is not read
  again.
- **Sources with no file.** Evals share texts of 64 KB, which go when they
  are full.
- **Nothing else points into a text.** The names of the pool, and the strings
  of the nodes that prism takes from the text (`PM_STRING_SHARED`), get bytes
  of their own after each parse.
- **The lines.** A line takes a byte, its length, and a mark for each 64
  bytes bounds the search (`fx_line_count`).

A build with `-DFX_TEXT_GUARD` finds a read with no `fx_text_need`
([development.md](development.md)).

## 3. The records

### 3.1 Call nodes (`FxCallCache`)

- **The shape of the arguments.** The record keeps `fx_args_dynamic` and
  `fx_has_forwarding` of the arguments. The first run of the node sets
  them, from the syntax. A call with a fixed count evaluates its arguments
  into a C array (`FX_ARGS`). One with a splat, `...` or a `**h` puts them
  one by one on the C stack as well (`fx_gather`), and its keywords after
  them with no Hash; only what has no room there, or is no plain Array or
  Hash with Symbols, goes to an Array and a Hash.
- **The method.** The record keeps the class id of the last receiver, the
  generation (`fx_lookup_gen`) and the `FxMethod*` (`fx_call_cached`):
  - The cache serves only an object of the program, as the receiver or as
    self. For such an object, `fx_call_self` and `fx_send_v` also look up
    the method first, so the cache changes no order.
  - A call with a receiver other than `self.` checks the visibility of the
    method at each call. A denied method takes the general path.
  - When the class has no such method, the call takes the general path.
    The global cache of `fx_find_method` serves that path.
- **The refinements.** After a `using` in any file, a call asks whether
  a refinement is active at its node (`fx_refined_call`). The answer
  needs the file of the node, which is a search of all the files. The
  record keeps the answer "none is active", with the count of `using`
  calls (`L.nusing`) of that time. The next `using` makes the record
  stale.

- **The lean path.** The record keeps whether the call takes
  `fx_call_lean`: a fixed count of at most three arguments, no block, no
  keywords, no `&.`, and a name that the call does not answer from its
  frame (`fx_call_special`: `require`, `binding`, `send`, `using` and
  their kin). Such a call puts its receiver and its arguments in one root
  frame and goes to `fx_fast_call`, then to the arms of
  `fx_call_dispatch`, which `fx_call_full` shares.

- **A call on a class.** With `on_class` set, the record keeps the
  singleton method of the class that is the receiver
  (`fx_call_on_class`). For a class of the program with no `new` of its
  own, the class keeps that its `new` is the plain one, with the counts of
  arguments seen (`new_argcs`) and the `initialize` (`FxClass.new_gen`,
  `new_init`). A class
  with no `===` of its own keeps that too (`eqq_gen`). All of them hold
  until `fx_lookup_gen` changes.

- **A program method on a builtin value.** `fx_call_on_value` keeps the
  method of the program that a String, an Array or nil answers with, such
  as `blank?`. A method of `Object` counts only when no builtin method of
  the class has the name (`fx_object_fallback_ok`).
- **The builtin methods of an object, a class and Kernel.** The table of
  `src/direct.c` names the C function of such a method and the kinds of
  receivers that it serves. When the class of the receiver has no method
  and no undef of the name, the record keeps the row in the field of the
  method (a `FxMethod` of the kind `FX_M_DIRECT`), and a hit calls the C
  function with no look at the name. `fx_send_v` asks the table for a send,
  a `&:sym` and a call from C. A function that finds a case it does not
  know (a wrong count of arguments, an odd argument) answers 0 before it
  changed anything, and the general path takes the call. The build with
  `FX_FAST_VERIFY` compares the pure rows with the general path. An
  exception, a Mutex, a Monitor and a Thread have rows too
  (`fx_call_on_value`), under the class id of their class.
- **`respond_to?`.** The answers are kept by (class, name), also the one
  that a `respond_to_missing?` has the word (`fx_responds_kept`).
- **`method_missing`.** When the general path had no answer for a name on an
  object of the program and `respond_to?(name, true)` finds none, the class
  and the name are kept (`fx_miss_keep`). The record of the node keeps no
  method then: the next call finds the kept miss (`fx_miss_kept`) and calls
  `method_missing` directly (`fx_miss_call`).

- **A name with no method.** When the lookup finds none for an object of
  the program, the second call that no arm answers asks what the name is
  then (`fx_miss_kind`, `FxCallCache.miss`): a miss, which goes straight to
  the `method_missing` of the class (`fx_call_missing`), or a function of
  Kernel that no class or module below Kernel has, which skips the arms of
  `fx_call_self` ahead of it (`fx_call_kernel`). Both come from the tables
  of `respond_to?`. An object whose class is under a builtin one takes the
  general path. The answer goes with the lookup, so `fx_lookup_gen` ends
  it.

### 3.1.1 Local variables (`FxSide.local`)

- A read, a write or an operator write of a local variable, and a
  required parameter, keep the index of the slot plus 1 (`fx_local_c`).
  The frame tells whether the record is right: the name at that index of
  its list of names. A node that runs under another list looks the name
  up again.

### 3.1.2 Parameter lists and keywords (`FxSide.shape`, `FxSide.kw`)

- The node of a parameter list keeps an `FxShape`: the counts, and for each
  parameter the slot in the frame and the node of its default. The first
  call that needs it makes it (`fx_shape_of`), so `fx_bind_list` binds by
  index. A def with required parameters alone needs none.
- The last argument of a call can be keywords alone (`m(1, a: 2, b: x)`,
  `FxCallCache.kwf`). Then the call keeps the values apart
  (`fx_call_kw`), and a def gets them in its slots with no Hash. The node
  of the keywords keeps the places of its names in the list that it bound
  last (`fx_kw_map`). The body of a `define_method`, the method of a `send`,
  the block of a Proc that the call runs and that of a `yield` get them in
  the same way (`fx_call_sent`, `fx_call_proc`, `fx_yield_kw`). When the list
  does not take exactly these names, or for any other callee, the values
  become a Hash (`fx_kw_box`) and the general path takes the call and raises
  the errors. A default of a parameter, or another thread, can run the same
  node with another callee before the values are in their slots, so
  `fx_bind_flat` tests the record again.

- The shape keeps whether the body of the def needs a Proc for its `&b`
  (`fx_block_use`). A def that only calls it, passes it on as `&b` or tests
  it gets none for a block literal (`fx_block_stays`): the slot holds the
  mark `fx_own_block`, and the call node goes to the block of the frame.
  Whatever else can read the slot puts the Proc there first: the copy of
  the frame to the heap (`fx_frame_heap`), an eval, and a call of a method
  that the program gives to Proc (`fx_block_param_real`). Each method that
  gets the block with `&b` may need a Proc: `fx_block_proc` keeps the first
  one with the block literal, so all of them see the same.
- The node of a super uses the same records: `super(a, k: x)` keeps the
  forms of its arguments in `FxSide.call` and the map with the node of the
  keywords; a super with no arguments passes the parameters on one by one
  and keeps the map in `FxSide.kw` of the super itself.

### 3.1.3 Global variables (`FxSide.gvar`)

- A read or a write of `$x` keeps the index of its slot in `L.globals`
  (`fx_gvar_kept`), or -1 for a name that the interpreter answers itself,
  such as `$stdout`. `fx_gvar_alias_gen` and the name of the slot tell
  whether the record is right: an `alias $new $old` can move the slots.

### 3.1.4 String literals (`FxSide.lit`)

One text has one frozen String (`fx_frozen_literal`, `src/walk.c`), which a
table finds by the bytes and keeps for the life of the process. The record
of the literal keeps the String of the first run, so the later ones hash
no text. A literal that is not frozen makes a new String at each run and
keeps none.

### 3.2 Instance variables (`FxIvarCache`)

- A node of `@x` keeps the class id and the slot of its last access. This
  covers the read, the write, the op-writes and the target of a multiple
  assignment.
- An accessor (`attr_reader`, `attr_writer`) has no node, so its
  `FxMethod` keeps the same cache.
- A hit compares only the class id in the box of `self` (`FX_IC_HIT`). The
  cache keeps only the id of an object of the program, which is no native
  object, and a slot never moves.
- A write through a hit still refuses a frozen object.
- A miss takes the general path (`fx_ivar_get`, `fx_ivar_set`), and then
  keeps the slot.
- A new object usually gets its variables in the order of the slots. A
  write to the slot after its last one appends the value directly.

### 3.3 Fields that the records do not keep

A measurement or the code showed that these fields do not pay:

- **The slot of a local variable.** `fx_local` does a linear search of the
  names of the frame, but the frames are small. A slot in the record
  costs more than the search: 0.7% more instructions on optcarrot, and
  1.2% more on fib(32).
- **The Symbol of the name of a call.** `fx_sym` answers it from one
  table already.
- **A mark for the fast path (`fx_fast_call`).** Its test at run time
  (`c->receiver && !blk && !kw`) costs about the same as a mark, and `blk`
  is a value of the run.

## 4. Measures on hold

The call records give about 5% on optcarrot, below the stop condition of
section 6. Thus these measures stay on hold.

- **Evaluation functions (measure 5 of design.md).** A function pointer in
  the record would replace the evaluation of one node, such as `a + b` of
  two Integers. The cost of maintenance is high:
  - Two dispatches live together: the switch of `fx_eval` and the
    function pointer. A change to a node kind needs an understanding of
    both.
  - A specialized evaluation is a second implementation of the semantics
    in `fx_eval`. A change of the semantics then needs two edits.
  - A change of form (two Integers, then Float, then general) is a state
    machine. It adds more points to keep correct: the interaction with
    `fx_reopened_builtins`, and oracle coverage of both paths.

  If this measure goes ahead, it has no change of form. The node keeps
  only a mark of the last result of `fx_fast_call`.
- **Jumps in the result (measure 4 of design.md).** Each evaluation would
  return its value and a state (`return`, `break`, `next`) in two words,
  in place of `L.ctl` in memory. It changes the return type of
  `fx_eval`, so it affects the whole walker.

## 5. Invariants

- **GC.** A record holds only an `FxMethod*` (from malloc), class ids,
  slot numbers, a generation and flags. It holds no GC object, so it needs
  no root. If a record must hold a GC object, it needs marks.
- **The life of `FxMethod`.** `fx_method_new` (`src/object.c`) allocates
  with calloc, and no code frees the result. A node cache can keep an old
  `FxMethod*`:
  - The generation check rejects it.
  - The pointer never points to freed memory.

  Thus the caches need no root and no management of lifetimes.
- **Invalidation.** A definition, an `include` or an `extend` increments
  the generation `fx_lookup_gen`, and thus makes every call cache old. On
  the singleton class of an object, it gives only that class a new number.
  `fx_methods_gen` is another count: the order of the changes, for `super`
  (`FxEntry.born`). A
  change of visibility writes the method in place, and the call checks the
  visibility each time. An ivar cache never becomes old, because a slot
  never moves.
- **Threads.** Walker code runs under the walker lock (design.md, section
  3.3.5). Thus the caches need no lock of their own.
- **Repeated `eval`.** Each parse adds numbers and records. `L.sources`
  keeps each parsed source too, so the table grows at about the same
  rate as the sources.
- **The host build and the console.** They use the same walker. The console
  parses each line, and each parse continues the global count. Thus the
  numbers do not overlap.
- **The numbers of prism.** `PM_NODE_INIT` only counts the nodes. Another
  start value does not change the parse. The count has 32 bits, so an
  overflow is very unlikely.

## 6. Priority and stop conditions

The main purposes of Fluxpinel are the dynamic layer of spinel and the
oracle. Speed must not damage them or the ease of maintenance.

Each measure keeps the semantics: `make test` and `make regress` agree
after each step. A step also shows its gain on a benchmark: `fib`, and
`examples/logq/queries/per_row_block.rb`, which calls into the walker
once for each row of the log.

These conditions stop the work, so that the optimization does not go on
by itself:

- If a measure gives less than 10%, do not start the next one. The time of
  optcarrot, 30 frames, decides. The count of user instructions
  (`perf stat`) helps against the noise of the times.
- When optcarrot runs at more than 20 fps, keep the measures of section 4
  on hold.
