# Records of the nodes

The walker keeps a record with a prism node: the shape of the arguments of
a call, the caches of a call and of an instance variable, and other things
that it finds once and uses again at each run of the node. This is measure
1 of [design.md](design.md), section 3.3.8. The records had a table of
their own, beside the tree, when this document got its name. They now lie
in front of the nodes, in the copy of the tree that the walker runs.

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
- `FxDef.node`, `FxBlock.node`, `defined?`, the prelude and the console
  keep prism nodes too.

A record is for one node kind, so the change went one kind at a time, and
the oracle checked each step.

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

## 2. The copy of the tree

prism makes each node with a `malloc` of its own, grows each list from 4
elements by doubling, and keeps what only the parser needs (the scopes, the
comments, the tokens). So the walker does not run the tree of the parser:

- **The parser takes its memory from an arena** (`fx_arena_on`,
  `src/tree.c`). The Makefile compiles prism with `PRISM_XALLOCATOR` and
  the functions of `src/prism_xallocator.h`, which are those of `malloc`
  when no arena is on. The arena of a thread is on from `pm_parser_init` to
  the end of `pm_parse`, where no other Ruby code runs. Its first chunk
  stays for the next parse, and the others go.
- **`fx_tree_keep` copies the tree** into one block of the exact size: a
  first walk counts the bytes, and a second one makes the copy, in the
  order that the walker meets the nodes. A text or a number that the parser
  made (an escape in a String, a big Integer) goes along. Then
  `fx_arena_end` frees the rest at once.
- **The table of the shapes** (`build/tree.inc`) tells the copy which
  fields of a node point to memory. `tools/tree_gen.rb` makes it from the
  `config.yml` of prism, so a new prism needs no change here.
- **The pool of the constants** is the one thing that the parses share.
  What it took from the arena moves to `malloc` in `fx_arena_off`.
- **A stack that runs out in a parse** raises SystemStackError by a jump out
  of it (`fx_parse_cut`). So the pool keeps its old table until the parse is
  over, and loses the names of a parse that did not end. Code that cannot
  be left in the middle asks `fx_def_short` before `fx_def_node` of a def
  that may have no node yet. `src/jit.c` does so, and then leaves the
  instruction to the interpreter for this one run (`J_LATE`). The next run
  finds the node, and compiles the call.

Only `fx_parse_in` and `fx_def_parse` make a tree that the walker
runs. `fx_session_state` (`src/console.c`) also parses, but only to see if
the input is complete, and discards that tree.

A record (`FxSide`) lies over the start of its node. It is a union of small
structs, one for each node kind:

- Its last 4 bytes are the `node_id` of the node, which only prism needs.
  Most records are no larger: the slot of a local variable, a Symbol, the
  mark of a block.
- The 4 bytes before are the kind and the flags of the node. No record uses
  them.
- Up to 24 bytes before the node are for a larger record: 16 for a call, 8
  for an instance variable, a global variable, a Regexp, the parameters of a
  def or a block, and a node with bytecode, and 24 for the places of the
  keywords of a call (`FxKwMap`), which no `FxSide` has (`fx_kw_rec`).
  `fx_side_room` gives the count of each kind, and the copy makes the room.

So `fx_side(n)` is a fixed distance from the node, and needs no table and
no memory for a node that has no record. The tree does not move, so an
`FxSide*` stays valid. Only the case of the walker for a kind reads or
writes the field of that kind, so the case makes sure of the kind. For a
new record, add the kind to `fx_side_room`: with none, the record would
be bytes of the node before. The body of a block or a def can be of two
kinds: statements, or a `BEGIN` node when it has a rescue, which has no
record. A build with `-DFX_SIDE_CHECK` stops at a node of a kind that is
not there. Run the tests with it once more with all code compiled:

```sh
touch src/main.c && make CC="cc -DFX_SIDE_CHECK" build/fluxpinel
FX_BC_AFTER=1 FX_JIT_AFTER=0 build/fluxpinel test/m3/block_rescue_iterators.rb
```

### 2.1 Defs without a tree

The trees themselves are most of the memory of a large program, and most
of its defs never run. A method names its def by a small record (`FxDef`):
the place of the def in the source text, and its node. The copy of a
required file has these records, and no parameters, no locals and no body of
a def (`fx_def_drops`, `src/load.c`). `fx_def_node(r)` answers the node, and
at the first use parses the def alone, in its place in the source text, so
the locations stay the same. So read the node by `fx_def_node`, and only for
the parameters or the body: the place of a def is `FxDef.at`, its name is
that of the method, and its arity is `FxDef.arity` (`fx_def_arity`), from the
first parse. What asks for the parameters and does not call the def
(`Method#parameters`) reads them by `fx_def_params`: the node that this makes
goes again, so a program that looks at all its methods does not keep the
trees of them all.

Each def node of a tree has the address of its record (`fx_def_of`), so each
run of one def gives its methods one record: they share the node, and with it
the objects of its literals.

A def keeps its nodes in these cases:

- It has no `end` (`def x = 1`), or its `end` is not the first word of its
  line and the def has a `<<`: the text of a heredoc could be behind it.
- It goes over more than one line, and a `<<` stands before it on its first
  line: the text of a heredoc could be between that line and the body.
- Its receiver is in parentheses: a `next` in there needs the block around
  the def.
- It holds a flip-flop, whose number counts those of the file, or a
  constant under `shareable_constant_value`.

Most of the defs that run do so while the program boots, and never again. So
a def can become source text once more (`fx_defs_rest`, `src/tree.c`):

- A full collection puts a mark on each def that such a parse gave a node
  (`FX_DEF_RESTS`). A call of the def takes the mark away, in the test that
  `fx_def_node` makes at each call.
- The next full collection frees the node of a def that still has the mark,
  with its bytecode.
- The node of a def goes once. After the parse at the next call, it stays.
  It also stays when the def was in use at some collections (`FX_DEF_ASKS`).
  So the marks end, and the processes after a fork share the pages of the
  defs.
- The node stays when something has a part of it: a frame of the def on any
  stack, a Proc or a Binding of the def or of a block in it
  (`FX_BLOCK_KEPT`, `fx_names_held`), a NameError of the file, whose mark
  reads the statement, or a Regexp literal that ran, as the next run must
  answer the same object. A def, a class or an `END` in the body keeps it
  too, and so does machine code (`src/jit.c`), which holds the places of its
  nodes.
- Code that has the node of a def in a C variable, and no frame of it, must not
  let another thread run (`fx_poll`): two full collections could pass. Code
  that makes objects meanwhile names the def in `fx_def_in_use`.

### 2.2 The code of a file that ran

The top level of a required file and its class bodies run once. So the copy
has more than one block (`FxTree`, `src/tree.c`), and `fx_ran_drop`
(`src/load.c`) frees some of them when the file has run:

- One block has the records of the defs, and the nodes of those that keep
  them. It stays.
- One block has the nodes that frames name: the program and each class,
  module, block and lambda, with no children. Such a node has the list of
  the local variables. The block goes, unless a Proc has one of the blocks,
  or a frame of the file is on the heap for a Proc or a Binding
  (`fx_names_hold`).
- One block is the rest of the code. It goes.
- One block is the parameters and the body of each block or lambda. It stays
  when a Proc has the block: `fx_block_proc` marks the node
  (`FX_BLOCK_KEPT`), and it can run at any time.

The whole tree stays for a file that holds a flip-flop, that raised, or
where a NameError was raised: the mark under its source reads the
statement.

The same holds for the text of an eval that no other eval can use again
(`fx_eval_keeps_state`): one that defines a method or a class, as the code
that a library generates does. The tree of any other eval stays whole, and
the next eval of the same text runs it.

So a struct that lives longer than the call must not keep a node, unless
it is the block of a Proc. For a def, it keeps the `FxDef`. A place in the
source is a pointer to its bytes (`FxConst.at`, `FxBtFrame.at`,
`fx_source_at`, `fx_line_at`), as a text keeps its addresses. To read the
bytes, call `fx_text_need` first (section 2.3).
A cache by node goes into the record of the node, and not into a table by
address. The main script, a `load` and the prelude keep their trees.

Discourse with its 48 plugins took 1000 MB after the boot with all trees,
805 MB with no body for the larger defs, and 660 MB with this section, when
each node still had a block of `malloc` and a table had the records.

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

### 3.2.1 String literals (`FxSide.lit`)

- A frozen literal keeps its String after its first run, so the next runs
  look nothing up. A literal of a file with `# frozen_string_literal:
  false` and a BINARY one keep nothing.
- One text has one String. The first run of a literal finds it in the table
  of the literals (`fx_frozen_literal`), which holds the Strings and
  nothing else: a frozen String keeps its bytes, so they are the key.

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

- **GC.** No mark goes through the records. A record holds an `FxMethod*`
  (from malloc), class ids, slot numbers, a generation and flags. The one
  GC object is the String of a literal, which the table of the literals
  keeps for good (`fx_lit_mark`). A record for another GC object needs such
  a holder.
- **The life of `FxMethod`.** `fx_method_alloc` (`src/object.c`) takes the
  methods from blocks that nothing frees. Only the methods of the singleton
  class of an object end, and a later method then has their memory. A node
  cache can keep an old `FxMethod*`:
  - The generation check rejects it.
  - The pointer always points to a method, old or new.

  Thus the caches need no root and no management of lifetimes. The fields of
  a kind of method (`FxMethod.kind`) share their place, so read them only
  after a look at the kind.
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
- **The parser in another thread.** A program can call the parser of prism
  through FFI (the prism gem), with no walker lock. So the arena is a
  variable of the thread, and a parse with no arena uses `malloc`.
- **The numbers of the constants.** The reads of a constant share a small
  cache (`fx_const_seen`, `src/walk.c`) that knows a node by its number, as
  the memory of a tree that went can have a new node. The copy of a tree
  gives each such node the next number (`L.node_ids`) as its `node_id`. The
  count has 32 bits, so an overflow is very unlikely.
- **The layout of `pm_node_t`.** The record depends on the place of the
  kind, the flags and the `node_id` in the struct. A static assert next to
  `FxSide` stops the build when a new prism changes it.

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
