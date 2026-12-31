/* tree.c -- the trees of prism as the walker keeps them.

   prism makes each node with a malloc of its own, grows each list by
   doubling, and keeps what only the parse reads. So a parse of Fluxpinel
   takes its memory from an arena, and what stays is a copy: the nodes in one
   block, in the order that the walker meets them, each list as long as it is.
   The copy has the record of a node (FxSide, docs/side-table.md) right before
   the node, for the kinds that have one. */

#include "prism_xallocator.h"

/* ---- the memory of a parse ---- */

typedef struct FxChunk {
  struct FxChunk *next;   /* the chunk before it */
  char *end;
  uint64_t bytes[];
} FxChunk;

typedef struct {
  FxChunk *chunks;        /* the last one first */
  char *at;               /* the free bytes of the last chunk start here */
  char *last;             /* the block given last, which can grow in place */
} FxArena;

/* The arena that prism takes its memory from, on this thread; NULL for malloc.
   Another thread can be in prism at the same time: an FFI call of the prism
   gem runs with no walker lock. */
static SP_TLS FxArena *fx_arena;

#define FX_CHUNK_FIRST ((size_t)256 << 10)
#define FX_CHUNK_MOST ((size_t)4 << 20)

/* One chunk stays for the next parse: most files and defs take no other one. */
static FxChunk *fx_chunk_kept;
static FxChunk *fx_chunks_cut;   /* those of a parse that did not end (fx_parse_cut) */

static FxChunk *fx_chunk_new(FxArena *a, size_t bytes) {
  sp_stack_touch(4096);   /* (an overflow comes here, and not in malloc) */
  FxChunk *c = malloc(sizeof *c + bytes);
  if (!c) sp_oom_die();
  c->next = a->chunks;
  c->end = (char *)c->bytes + bytes;
  a->chunks = c;
  a->at = (char *)c->bytes;
  return c;
}

static void *fx_arena_get(FxArena *a, size_t size) {
  size = size ? (size + 7) & ~(size_t)7 : 8;
  if ((size_t)(a->chunks->end - a->at) < size) {
    size_t bytes = 2 * (size_t)(a->chunks->end - (char *)a->chunks->bytes);
    if (bytes > FX_CHUNK_MOST) bytes = FX_CHUNK_MOST;
    fx_chunk_new(a, bytes < size ? size : bytes);
  }
  a->last = a->at;
  a->at += size;
  return a->last;
}

/* The chunk of the arena that has the byte at p, or NULL: p is memory of malloc, or of the source. */
static const FxChunk *fx_arena_chunk(const FxArena *a, const void *p) {
  for (const FxChunk *c = a->chunks; c; c = c->next)
    if ((const char *)p >= (const char *)c->bytes && (const char *)p < c->end) return c;
  return NULL;
}

void *fx_pm_malloc(size_t size) { return fx_arena ? fx_arena_get(fx_arena, size) : malloc(size); }

void *fx_pm_calloc(size_t count, size_t size) {
  if (!fx_arena) return calloc(count, size);
  if (size && count > SIZE_MAX / 2 / size) sp_oom_die();
  return memset(fx_arena_get(fx_arena, count * size), 0, count * size);
}

void *fx_pm_realloc(void *p, size_t size) {
  FxArena *a = fx_arena;
  if (!a) return realloc(p, size);
  if (!p) return fx_arena_get(a, size);
  const FxChunk *c = fx_arena_chunk(a, p);
  if (!c) return realloc(p, size);   /* (the pool of the constants, from the parses before) */
  if (p == (void *)a->last && size <= (size_t)(c->end - (char *)p)) {
    a->at = (char *)p + ((size + 7) & ~(size_t)7);
    return p;
  }
  /* the arena does not know the size of the block: what follows it goes along, up to the new one */
  char *q = fx_arena_get(a, size);
  const char *to = q > (char *)p && q < c->end ? q : c->end;
  const size_t rest = (size_t)(to - (char *)p);
  memcpy(q, p, rest < size ? rest : size);
  return q;
}

void fx_pm_free(void *p) {
  FxArena *a = fx_arena;
  if (a && p == (void *)L.pool.buckets) return;   /* (fx_arena_off does it: L.pool has the table until the parse is over) */
  if (a && p && p == (void *)a->last) a->at = a->last, a->last = NULL;
  else if (!a || (p && !fx_arena_chunk(a, p))) free(p);
}

static void fx_arena_end(FxArena *a) {
  for (FxChunk *c = a->chunks, *next; c; c = next) {
    next = c->next;
    if (!next && !fx_chunk_kept) fx_chunk_kept = c;   /* (the first one) */
    else free(c);
  }
  a->chunks = NULL;
}

/* From here to fx_arena_off, the parser of this thread takes its memory from a. */
static void fx_arena_on(FxArena *a) {
  if (fx_chunks_cut) {
    FxArena cut = { .chunks = fx_chunks_cut };
    fx_chunks_cut = NULL;
    fx_arena_end(&cut);
  }
  *a = (FxArena){ .chunks = fx_chunk_kept };
  fx_chunk_kept = NULL;
  if (a->chunks) a->at = (char *)a->chunks->bytes;
  else fx_chunk_new(a, FX_CHUNK_FIRST);
  fx_arena = a;
}

/* The parse is over. The table of the shared pool of the constants moves to
   memory that stays, when it grew. (fx_names_keep does it for the names.) */
static void fx_arena_off(FxArena *a, pm_constant_pool_t *pool) {
  fx_arena = NULL;
  if (!fx_arena_chunk(a, pool->buckets)) return;
  const size_t buckets = pool->capacity * sizeof *pool->buckets;
  const size_t bytes = buckets + pool->capacity * sizeof *pool->constants;
  char *t = malloc(bytes);
  if (!t) sp_oom_die();
  memcpy(t, pool->buckets, bytes);
  free(L.pool.buckets);
  pool->buckets = (pm_constant_pool_bucket_t *)(void *)t;
  pool->constants = (pm_constant_t *)(void *)(t + buckets);
}

/* A stack that runs out in a parse raises SystemStackError by a jump out of it, past fx_arena_off. The names that the
   parse added have their bytes in the arena or in its source. They came last, so the table without them is the one that
   was there before. (This runs in the fault handler: no malloc and no free.) */
static void (*fx_overflow_raise)(void);
static void fx_parse_cut(void) {
  const FxArena *a = fx_arena;
  if (a) {
    fx_arena = NULL;
    fx_chunks_cut = a->chunks;
    for (uint32_t i = 0; i < L.pool.capacity; i++)
      if (L.pool.buckets[i].id > L.pool.size) L.pool.buckets[i] = (pm_constant_pool_bucket_t){ 0 };
  }
  fx_overflow_raise();
}

/* ---- the shape of a node ---- */

enum { FX_FIELD_NODE, FX_FIELD_LIST, FX_FIELD_IDS, FX_FIELD_STRING, FX_FIELD_INTEGER };
typedef struct { uint16_t at, kind; } FxNodeField;          /* the offset of a field, and what it holds */
typedef struct { uint16_t size, first, n; } FxNodeShape;    /* the bytes of a node kind, and its fields */

#include "tree.inc"   /* tools/tree_gen.rb: fx_node_fields, fx_node_shapes */

/* ---- the copy ----

   The top level of a required file and its class bodies run once, so their
   nodes go when the file has run (fx_ran_drop). The copy of such a file has
   more than one block:

   - The block that stays: the record of each def (FxDef). The def itself is
     source text (fx_def_drops), or the block has its nodes too.
   - One block for the nodes that frames name: the program and each class,
     module, block and lambda, with the lists of their local variables, and
     the body node of a class. It stays when a Proc has one of the blocks, or
     when a frame of the file is on the heap for a Proc or a Binding.
   - One block for the code that runs once.
   - One block for the parameters and the body of each block and lambda: it
     stays when a Proc has the block (FX_BLOCK_KEPT).

   Any other tree is one block, and stays. */

enum { FX_PART_STAYS, FX_PART_ONCE, FX_PART_FRAMES, FX_PARTS };

/* A def node of the tree that is copied: the copy has no parameters and no body, as its FxDef has the text alone.
   (prism has no flag of a def node.) */
#define FX_DEF_DROPS ((pm_node_flags_t)0x4000)

/* A block of memory of the copy. Also a class, a module and the program, with
   no memory: the node is in FX_PART_FRAMES, and its children go with the part around it. */
typedef struct {
  char *mem;              /* the free bytes start here, while the copy is made */
  size_t size;
  pm_node_t *node;        /* the copy of the node whose children these are */
  uint32_t end;           /* the parts after this one and before end are inside it */
} FxPart;

typedef struct { pm_node_t *n; uint32_t part; } FxCodeNode;

/* What fx_ran_drop frees when a file has run. */
typedef struct FxTree {
  FxPart *parts;
  uint32_t nparts, parts_cap;
  uint32_t ncodes, nplaces;
  FxCodeNode *codes;      /* the nodes that can have bytecode or a FxShape, and the part of each */
  FxPlace *places;        /* the places in the text of the defs */
} FxTree;

typedef struct {
  FxTree t;
  const FxArena *arena;
  const FxSource *s;      /* the file whose defs stay source text (fx_def_drops), or NULL */
  FxDef *def;             /* the root is the node of this def (fx_def_keep), else NULL */
  char *mem;              /* the tree of a def that can go again (fx_def_place) */
  uint32_t *places;
  uint32_t nplaces;
  bool asks, fixed;       /* the tree is such a one; a node in it must stay */
  bool copies;            /* the second walk: the parts have their memory */
  bool flip;              /* a flip-flop counts those before it in the tree of the file (fx_flip_bit) */
} FxCopy;

static bool fx_def_drops(const FxSource *s, const pm_def_node_t *d);   /* load.c */

static uint32_t fx_part_new(FxCopy *c) {
  FxTree *t = &c->t;
  if (c->copies) return t->nparts++;
  if (t->nparts == t->parts_cap) {
    t->parts_cap = t->parts_cap ? t->parts_cap * 2 : 8;
    t->parts = realloc(t->parts, sizeof *t->parts * t->parts_cap);
    if (!t->parts) sp_oom_die();
  }
  t->parts[t->nparts] = (FxPart){ 0 };
  return t->nparts++;
}

/* Room for size bytes in the part; NULL while the bytes are counted. */
static inline char *fx_part_get(FxCopy *c, uint32_t part, size_t size) {
  FxPart *p = &c->t.parts[part];
  size = (size + 7) & ~(size_t)7;
  if (!c->copies) { p->size += size; return NULL; }
  char *at = p->mem;
  p->mem += size;
  return at;
}

/* Bytes that a node points to: those in the arena move to the part. */
static const void *fx_part_bytes(FxCopy *c, uint32_t part, const void *from, size_t size) {
  if (!from || !fx_arena_chunk(c->arena, from)) return from;
  if (!size) return "";
  char *to = fx_part_get(c, part, size);
  return to ? memcpy(to, from, size) : from;
}

/* The text of a String, a Symbol or a Regexp. Nothing may point into the text of a source (text.c), so its bytes move
   too, unless a name has the same ones, which stay. */
static const uint8_t *fx_part_string(FxCopy *c, uint32_t part, const pm_string_t *b) {
  if (b->type == PM_STRING_CONSTANT) return b->source;
  if (!b->length) return (const uint8_t *)"";
  const uint8_t *name = fx_name_bytes(b->source, b->length);
  if (name) return name;
  char *to = fx_part_get(c, part, b->length);
  return to ? memcpy(to, b->source, b->length) : NULL;
}

/* The place of the node n and of all under it (the code in a heredoc is behind the node that has it). */
static bool fx_place_visit(const pm_node_t *n, void *data) {
  FxPlace *p = data;
  if (n->location.start < p->from) p->from = n->location.start;
  if (n->location.end > p->to) p->to = n->location.end;
  return true;
}
static FxPlace fx_place_of(const pm_node_t *n) {
  FxPlace p = { n->location.start, n->location.end };
  pm_visit_node(n, fx_place_visit, &p);
  return p;
}

/* The bytes of the record of a node that are before the node. */
static inline size_t fx_tree_room(enum pm_node_type kind) {
  const int room = fx_side_room(kind);
  return room > 0 ? (size_t)room : 0;
}

/* A def alone (fx_def_keep): the place of each node that fx_def_held asks
   later. at is where the node goes in the block. A definition, a flip-flop
   and an END { } have their nodes for good. */
static void fx_def_place(FxCopy *c, enum pm_node_type kind, size_t at) {
  switch (kind) {
    case PM_DEF_NODE: case PM_CLASS_NODE: case PM_MODULE_NODE: case PM_SINGLETON_CLASS_NODE:
    case PM_FLIP_FLOP_NODE: case PM_POST_EXECUTION_NODE:
      c->fixed = true;
      break;
    case PM_STATEMENTS_NODE: case PM_BEGIN_NODE: case PM_WHILE_NODE: case PM_UNTIL_NODE: case PM_PARAMETERS_NODE:
    case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
    case PM_REGULAR_EXPRESSION_NODE: case PM_INTERPOLATED_REGULAR_EXPRESSION_NODE:
    case PM_MATCH_LAST_LINE_NODE: case PM_INTERPOLATED_MATCH_LAST_LINE_NODE:
      if (c->copies) c->places[c->nplaces] = (uint32_t)at;
      c->nplaces++;
      break;
    default: break;
  }
}

/* The record of the def node n, in the part that stays; the node goes to copy. */
static void fx_def_note(FxCopy *c, const pm_node_t *n, pm_def_node_t *copy) {
  FxDef *r = c->def ? c->def : (FxDef *)(void *)fx_part_get(c, FX_PART_STAYS, sizeof *r);
  if (copy) {
    if (!c->def) {
      const int arity = n->flags & FX_DEF_DROPS ? (int)n->node_id : FX_DEF_ASK;
      *r = (FxDef){ .at = n->location.start, .len = (uint32_t)(n->location.end - n->location.start) & FX_DEF_LEN_MAX,
                    .arity = arity < -127 || arity > 127 ? FX_DEF_ASK : arity };
    }
    r->tree = n->flags & FX_DEF_DROPS ? FX_DEF_RESTS : (uintptr_t)copy;
    copy->equal_loc.start = (const uint8_t *)r;
    copy->base.flags &= (pm_node_flags_t)~FX_DEF_DROPS;
  }
  c->def = NULL;
}

/* The copy of n: the node goes to the part own, and its children to the part
   in. The first walk counts the bytes of each part and the second one makes
   the copy, so both take the parts in the same order. */
static pm_node_t *fx_tree_copy(FxCopy *c, const pm_node_t *n, uint32_t own, uint32_t in) {
  const enum pm_node_type kind = PM_NODE_TYPE(n);
  const FxNodeShape *shape = &fx_node_shapes[kind];
  const pm_node_t *body = NULL;   /* the body of a class, whose own node the frame of the class has */
  uint32_t part = 0;
  bool frame = false, code = false;
  if (kind == PM_FLIP_FLOP_NODE) c->flip = true;
  if (in != FX_PART_STAYS) switch (kind) {
    case PM_DEF_NODE: {
      pm_def_node_t *d = (pm_def_node_t *)n;
      if (!c->copies && c->s && fx_def_drops(c->s, d)) {
        d->base.node_id = (uint32_t)fx_params_arity(d->parameters, 1);   /* (for fx_def_note, in the second walk) */
        d->parameters = NULL;
        d->body = NULL;
        d->locals = (pm_constant_id_list_t){ 0 };
        d->base.flags |= FX_DEF_DROPS;
      }
      if (c->copies) c->t.places[c->t.nplaces] = fx_place_of(n);
      c->t.nplaces++;
      if (!(n->flags & FX_DEF_DROPS)) own = in = FX_PART_STAYS;
      break;
    }
    case PM_POST_EXECUTION_NODE:
      if (c->copies) c->t.places[c->t.nplaces] = fx_place_of(n);
      c->t.nplaces++;
      own = in = FX_PART_STAYS;
      break;
    case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
      own = FX_PART_FRAMES;
      in = part = fx_part_new(c);
      break;
    case PM_CLASS_NODE: frame = true; body = ((const pm_class_node_t *)n)->body; break;
    case PM_MODULE_NODE: frame = true; body = ((const pm_module_node_t *)n)->body; break;
    case PM_SINGLETON_CLASS_NODE: frame = true; body = ((const pm_singleton_class_node_t *)n)->body; break;
    case PM_PROGRAM_NODE: frame = true; body = (const pm_node_t *)((const pm_program_node_t *)n)->statements; break;
    case PM_STATEMENTS_NODE: case PM_BEGIN_NODE: case PM_WHILE_NODE: case PM_UNTIL_NODE: case PM_PARAMETERS_NODE:
      code = own != FX_PART_STAYS;
      break;
    default: break;
  }
  if (frame) {
    own = FX_PART_FRAMES;
    part = fx_part_new(c);
  }
  const size_t room = fx_tree_room(kind);
  char *to = fx_part_get(c, own, room + shape->size);
  pm_node_t *copy = NULL;
  if (to) {
    copy = (pm_node_t *)(void *)(to + room);
    memset(to, 0, room);
    memcpy(copy, n, shape->size);
    /* the record of the node has its last part here (FxSide); a read of a
       constant has the number that fx_const_seen knows it by */
    copy->node_id = kind == PM_CONSTANT_READ_NODE || kind == PM_CONSTANT_PATH_NODE ? ++L.node_ids : 0;
    if (code) c->t.codes[c->t.ncodes] = (FxCodeNode){ copy, own };
  }
  if (c->asks && !c->def) fx_def_place(c, kind, copy ? (size_t)((char *)copy - c->mem) : 0);
  if (kind == PM_DEF_NODE) fx_def_note(c, n, (pm_def_node_t *)copy);
  c->t.ncodes += code;
  for (const FxNodeField *f = &fx_node_fields[shape->first], *end = f + shape->n; f < end; f++) {
    const void *from = (const char *)n + f->at;
    void *dst = copy ? (char *)copy + f->at : NULL;
    switch (f->kind) {
      case FX_FIELD_NODE: {
        pm_node_t *k;
        memcpy(&k, from, sizeof k);   /* (the field can have the type of one node kind) */
        if (!k) break;
        k = fx_tree_copy(c, k, k == body ? FX_PART_FRAMES : in, in);
        if (dst) memcpy(dst, &k, sizeof k);
        break;
      }
      case FX_FIELD_LIST: {
        const pm_node_list_t *l = from;
        pm_node_t **nodes = l->size ? (pm_node_t **)(void *)fx_part_get(c, in, l->size * sizeof *nodes) : NULL;
        if (dst) *(pm_node_list_t *)dst = (pm_node_list_t){ .size = l->size, .capacity = l->size, .nodes = nodes };
        for (size_t i = 0; i < l->size; i++) {
          pm_node_t *k = fx_tree_copy(c, l->nodes[i], in, in);
          if (nodes) nodes[i] = k;
        }
        break;
      }
      case FX_FIELD_IDS: {
        const pm_constant_id_list_t *l = from;
        pm_constant_id_t *ids = (pm_constant_id_t *)fx_part_bytes(c, own, l->ids, l->size * sizeof *l->ids);
        if (!l->size) ids = NULL;
        if (dst)
          *(pm_constant_id_list_t *)dst = (pm_constant_id_list_t){ .size = l->size, .capacity = l->size, .ids = ids };
        break;
      }
      case FX_FIELD_STRING: {
        const pm_string_t *b = from;
        const uint8_t *bytes = fx_part_string(c, own, b);
        if (dst) *(pm_string_t *)dst = (pm_string_t){ .source = bytes, .length = b->length, .type = PM_STRING_CONSTANT };
        break;
      }
      case FX_FIELD_INTEGER: {
        const pm_integer_t *i = from;
        const void *values = fx_part_bytes(c, own, i->values, i->length * sizeof *i->values);
        if (dst) ((pm_integer_t *)dst)->values = (uint32_t *)values;
        break;
      }
    }
  }
  if (part) {
    c->t.parts[part].node = copy;
    c->t.parts[part].end = c->t.nparts;
  }
  return copy;
}

static void fx_tree_free(FxTree *t) {
  if (!t) return;
  free(t->parts);
  free(t->codes);
  free(t->places);
  free(t);
}

/* The tree of root, which a parse with the arena a made, in memory that stays.
   With once, the code runs one time: *once tells fx_ran_drop what goes then,
   or is NULL when all of the tree stays. The defs of s stay source text. */
static pm_node_t *fx_tree_keep(const pm_node_t *root, FxTree **once, const FxSource *s, const FxArena *a) {
  FxCopy c = { .arena = a, .s = s };
  const uint32_t in = once ? FX_PART_ONCE : FX_PART_STAYS;
  for (int i = 0; i < FX_PARTS; i++) fx_part_new(&c);
  fx_tree_copy(&c, root, in, in);
  for (uint32_t i = 0; i < c.t.nparts; i++)
    if (c.t.parts[i].size && !(c.t.parts[i].mem = malloc(c.t.parts[i].size))) sp_oom_die();
  if (c.t.ncodes && !(c.t.codes = malloc(sizeof *c.t.codes * c.t.ncodes))) sp_oom_die();
  if (c.t.nplaces && !(c.t.places = malloc(sizeof *c.t.places * c.t.nplaces))) sp_oom_die();
  c.copies = true;
  c.t.nparts = FX_PARTS;
  c.t.ncodes = c.t.nplaces = 0;
  pm_node_t *copy = fx_tree_copy(&c, root, in, in);
  for (uint32_t i = 0; i < c.t.nparts; i++)
    if (c.t.parts[i].size) c.t.parts[i].mem -= c.t.parts[i].size;
  FxTree *t = malloc(sizeof *t);
  if (!t) sp_oom_die();
  *t = c.t;
  if (once && !c.flip) *once = t;
  else {
    fx_tree_free(t);
    if (once) *once = NULL;
  }
  return copy;
}

/* The body of a class that ran: the frame of the class keeps its node, for its place. */
static void fx_tree_body_ran(pm_node_t *b) {
  if (!b) return;
  if (PM_NODE_TYPE_P(b, PM_STATEMENTS_NODE)) {
    ((pm_statements_node_t *)b)->body = (pm_node_list_t){ 0 };
  } else {
    pm_begin_node_t *g = (pm_begin_node_t *)b;
    g->statements = NULL;
    g->rescue_clause = NULL;
    g->else_clause = NULL;
    g->ensure_clause = NULL;
  }
}

/* Whether a frame on the heap or a Proc has the node n of FX_PART_FRAMES. */
static bool fx_frame_node_held(const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
    case PM_BLOCK_NODE: return n->flags & FX_BLOCK_KEPT || fx_names_held(&((const pm_block_node_t *)n)->locals);
    case PM_LAMBDA_NODE: return n->flags & FX_BLOCK_KEPT || fx_names_held(&((const pm_lambda_node_t *)n)->locals);
    case PM_PROGRAM_NODE: return fx_names_held(&((const pm_program_node_t *)n)->locals);
    case PM_CLASS_NODE: return fx_names_held(&((const pm_class_node_t *)n)->locals);
    case PM_MODULE_NODE: return fx_names_held(&((const pm_module_node_t *)n)->locals);
    default: return fx_names_held(&((const pm_singleton_class_node_t *)n)->locals);
  }
}

/* The code of the tree t ran to its end: frees what no code can reach again.
   What can run again is a def, and a block that a Proc has. The rest of the
   text goes too. */
static void fx_tree_ran(FxTree *t, FxSource *s) {
  FxPart *parts = t->parts;
  bool held = false;
  for (uint32_t i = FX_PARTS; i < t->nparts && !held; i++) held = fx_frame_node_held(parts[i].node);
  /* (the machine code of a yield knows a block by the place of its node, which no other block may get) */
  for (uint32_t i = 0; i < t->ncodes && !held; i++)
    held = !PM_NODE_TYPE_P(t->codes[i].n, PM_PARAMETERS_NODE) && fx_bc_jitted(t->codes[i].n);
  if (held) parts[FX_PART_FRAMES].mem = NULL;
  for (uint32_t i = FX_PARTS; held && i < t->nparts; i++) {
    pm_node_t *n = parts[i].node;
    switch (PM_NODE_TYPE(n)) {
      case PM_BLOCK_NODE:
      case PM_LAMBDA_NODE:
        if (n->flags & FX_BLOCK_KEPT) {
          /* the block stays, with all that is in it */
          t->places = realloc(t->places, sizeof *t->places * (t->nplaces + 1));
          if (!t->places) sp_oom_die();
          t->places[t->nplaces++] = fx_place_of(n);
          for (const uint32_t end = parts[i].end; i < end; i++) parts[i].mem = NULL;
          i--;
          break;
        }
        if (PM_NODE_TYPE_P(n, PM_BLOCK_NODE)) ((pm_block_node_t *)n)->parameters = ((pm_block_node_t *)n)->body = NULL;
        else ((pm_lambda_node_t *)n)->parameters = ((pm_lambda_node_t *)n)->body = NULL;
        break;
      case PM_PROGRAM_NODE: fx_tree_body_ran((pm_node_t *)((pm_program_node_t *)n)->statements); break;
      case PM_CLASS_NODE: {
        pm_class_node_t *k = (pm_class_node_t *)n;
        k->constant_path = k->superclass = NULL;
        fx_tree_body_ran(k->body);
        break;
      }
      case PM_MODULE_NODE:
        ((pm_module_node_t *)n)->constant_path = NULL;
        fx_tree_body_ran(((pm_module_node_t *)n)->body);
        break;
      default:
        ((pm_singleton_class_node_t *)n)->expression = NULL;
        fx_tree_body_ran(((pm_singleton_class_node_t *)n)->body);
        break;
    }
  }
  /* (a part with no memory has no node, or stays) */
  for (uint32_t i = 0; i < t->ncodes; i++)
    if (parts[t->codes[i].part].mem) fx_code_free(t->codes[i].n);
  for (uint32_t i = FX_PART_ONCE; i < t->nparts; i++) free(parts[i].mem);
  if (!held) s->root = NULL;
#ifdef FX_KERNEL
  if (!s->of_kernel) (void)fx_host_own_code(s->start);   /* (it reads the whole text) */
#endif
  fx_text_keep(s, t->places, t->nplaces);
  fx_tree_free(t);
}

/* ---- a def that rests ----

   Much of the code of a large program runs while it boots, and never again.
   A full collection puts a mark on each def that fx_def_parse gave a node
   (FX_DEF_RESTS), and the next call of the def takes it away, in the test
   that fx_def_node makes at each call. A def that has the mark at the next
   full collection is source text again, as before its first call. This
   happens once for a def: when a call parses it again, its node stays, so a
   def that runs now and then costs one more parse.

   A def that was in use FX_DEF_ASKS times stays too. So the collector soon
   has nothing to ask and no mark to write: a process that forks shares the
   pages of the defs with its children. */

enum { FX_DEF_ASKS = 4 };

typedef struct {
  FxDef *def;
  uint32_t size;      /* the bytes of the tree; the places of fx_def_place come after them */
  uint32_t nplaces;
  uint32_t asked;     /* how many times the def was in use */
} FxDefTree;
static struct {
  FxDefTree *v;
  size_t n, cap;
} fx_def_trees;

/* Gives the def r its node: a copy of d, which a parse with the arena a made. */
static void fx_def_keep(FxDef *r, const pm_def_node_t *d, const FxArena *a) {
  FxCopy c = { .arena = a, .def = r, .asks = !r->again };
  const uint32_t part = fx_part_new(&c);   /* FX_PART_STAYS */
  fx_tree_copy(&c, &d->base, part, part);
  const size_t size = c.t.parts[part].size;
  if (c.fixed || size > UINT32_MAX) c.asks = false;
  const uint32_t nplaces = c.asks ? c.nplaces : 0;
  c.mem = malloc(size + nplaces * sizeof *c.places);
  if (!c.mem) sp_oom_die();
  c.t.parts[part].mem = c.mem;
  c.places = (uint32_t *)(void *)(c.mem + size);
  c.nplaces = 0;
  c.def = r;
  c.copies = true;
  fx_tree_copy(&c, &d->base, part, part);
  free(c.t.parts);
  if (!c.asks) return;
  if (fx_def_trees.n == fx_def_trees.cap) {
    fx_def_trees.cap = fx_def_trees.cap ? fx_def_trees.cap * 2 : 64;
    fx_def_trees.v = realloc(fx_def_trees.v, sizeof *fx_def_trees.v * fx_def_trees.cap);
    if (!fx_def_trees.v) sp_oom_die();
  }
  fx_def_trees.v[fx_def_trees.n++] = (FxDefTree){ .def = r, .size = (uint32_t)size, .nplaces = nplaces };
}

/* Whether something still has a node of the def d, whose tree is at mem: a
   Proc or a frame on the heap the def or one of its blocks (fx_block_proc,
   fx_frame_heap), machine code (jit.c), a Regexp literal the object that its next run must answer
   too, or a NameError the statement that its message shows (fx_mark_note). */
static bool fx_def_held(const FxDefTree *t, const pm_def_node_t *d, char *mem) {
  if (fx_source_at(t->def->at)->kept || (uintptr_t)L.bt_node - (uintptr_t)mem < t->size) return true;
  if (fx_names_held(&d->locals)) return true;
  const uint32_t *places = (const uint32_t *)(void *)(mem + t->size);
  for (uint32_t i = 0; i < t->nplaces; i++) {
    const pm_node_t *n = (const pm_node_t *)(void *)(mem + places[i]);
    switch (PM_NODE_TYPE(n)) {
      case PM_PARAMETERS_NODE: break;
      case PM_STATEMENTS_NODE: case PM_BEGIN_NODE: case PM_WHILE_NODE: case PM_UNTIL_NODE:
        if (fx_bc_jitted(n)) return true;
        break;
      case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
        if (fx_frame_node_held(n)) return true;
        break;
      default:
        if (fx_side(n)->re) return true;
        break;
    }
  }
  return false;
}

/* A def goes back to source text. */
static void fx_def_drop(const FxDefTree *t, char *mem) {
  const uint32_t *places = (const uint32_t *)(void *)(mem + t->size);
  for (uint32_t i = 0; i < t->nplaces; i++) {
    const pm_node_t *n = (const pm_node_t *)(void *)(mem + places[i]);
    if (fx_kind_has_code(PM_NODE_TYPE(n)) || PM_NODE_TYPE_P(n, PM_PARAMETERS_NODE)) fx_code_free(n);
  }
  free(mem);
  t->def->tree = FX_DEF_RESTS;
  t->def->again = 1;
}

static void fx_def_used(FxDef *r) {
  if (r->tree != FX_DEF_RESTS) r->tree &= ~FX_DEF_RESTS;
}

/* A full collection, whose marks are complete: all other threads stand still. */
static void fx_defs_rest(void) {
  if (!fx_def_trees.n || fx_bc_busy || fx_jit_busy) return;
  if (fx_def_in_use) fx_def_used(fx_def_in_use);
  /* a def that runs now is in use, also when the call is an old one */
  for (int i = 0; i < L.fstacks_cap; i++) {
    const FxFrameStack *s = L.fstacks[i].fs;
    for (int k = 0; s && k < s->depth; k++) {
      const FxMethod *m = fx_fs_method(s, k);
      if (m && m->kind == FX_M_DEF) fx_def_used(m->def);
    }
  }
  size_t keep = 0;
  for (size_t i = 0; i < fx_def_trees.n; i++) {
    FxDefTree t = fx_def_trees.v[i];
    FxDef *r = t.def;
    if (!(r->tree & FX_DEF_RESTS)) {
      if (t.asked++ == FX_DEF_ASKS) continue;
      r->tree |= FX_DEF_RESTS;
      fx_def_trees.v[keep++] = t;
      continue;
    }
    r->tree &= ~FX_DEF_RESTS;
    const pm_def_node_t *d = (const pm_def_node_t *)r->tree;
    char *mem = (char *)r->tree - fx_tree_room(PM_DEF_NODE);
    if (!fx_def_held(&t, d, mem)) fx_def_drop(&t, mem);
  }
  fx_def_trees.n = keep;
}
