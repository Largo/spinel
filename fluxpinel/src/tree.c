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

static FxChunk *fx_chunk_new(FxArena *a, size_t bytes) {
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
  /* the arena does not know the size of the block: what follows it goes along */
  const size_t rest = (size_t)(c->end - (char *)p);
  void *q = fx_arena_get(a, size);
  memcpy(q, p, rest < size ? rest : size);
  return q;
}

void fx_pm_free(void *p) {
  FxArena *a = fx_arena;
  if (a && p && p == (void *)a->last) a->at = a->last, a->last = NULL;
  else if (!a || (p && !fx_arena_chunk(a, p))) free(p);
}

/* From here to fx_arena_off, the parser of this thread takes its memory from a. */
static void fx_arena_on(FxArena *a) {
  *a = (FxArena){ .chunks = fx_chunk_kept };
  fx_chunk_kept = NULL;
  if (a->chunks) a->at = (char *)a->chunks->bytes;
  else fx_chunk_new(a, FX_CHUNK_FIRST);
  fx_arena = a;
}

/* The parse is over. What the shared pool of the constants took from the arena
   moves to memory that stays: its table, when it grew, and the names since the
   constant from that the source does not have as text (`@x` of attr, a name
   with an escape). */
static void fx_arena_off(FxArena *a, pm_constant_pool_t *pool, uint32_t from) {
  fx_arena = NULL;
  if (fx_arena_chunk(a, pool->buckets)) {
    const size_t buckets = pool->capacity * sizeof *pool->buckets;
    const size_t bytes = buckets + pool->capacity * sizeof *pool->constants;
    char *t = malloc(bytes);
    if (!t) sp_oom_die();
    memcpy(t, pool->buckets, bytes);
    pool->buckets = (pm_constant_pool_bucket_t *)(void *)t;
    pool->constants = (pm_constant_t *)(void *)(t + buckets);
  }
  for (uint32_t i = from; i < pool->size; i++) {
    pm_constant_t *k = &pool->constants[i];
    if (!fx_arena_chunk(a, k->start)) continue;
    uint8_t *t = malloc(k->length + 1);
    if (!t) sp_oom_die();
    memcpy(t, k->start, k->length);
    k->start = t;
  }
}

static void fx_arena_end(FxArena *a) {
  for (FxChunk *c = a->chunks, *next; c; c = next) {
    next = c->next;
    if (!next && !fx_chunk_kept) fx_chunk_kept = c;   /* (the first one) */
    else free(c);
  }
  a->chunks = NULL;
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

   - The block that stays: each def as a whole, and the node itself of each
     class, module, block and lambda, whose list of local variables a frame
     names that a Proc or a Binding keeps.
   - One block for the code that runs once.
   - One block for the parameters and the body of each block and lambda: it
     stays when a Proc has the block (FX_BLOCK_KEPT).

   Any other tree is one block, and stays. */

enum { FX_PART_STAYS, FX_PART_ONCE, FX_PARTS };

/* A block of memory of the copy. Also a class, a module and the program, with
   no memory: the node stays, and its children go with the part around it. */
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
  uint32_t ncodes;
  FxCodeNode *codes;      /* the nodes that can have bytecode, and the part of each */
} FxTree;

typedef struct {
  FxTree t;
  const FxArena *arena;
  const FxSource *s;      /* the file whose defs stay source text (fx_def_drops), or NULL */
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

/* Bytes that a node points to: those in the arena move to the part, and those of the source stay there. */
static const void *fx_part_bytes(FxCopy *c, uint32_t part, const void *from, size_t size) {
  if (!from || !fx_arena_chunk(c->arena, from)) return from;
  if (!size) return "";
  char *to = fx_part_get(c, part, size);
  return to ? memcpy(to, from, size) : from;
}

/* The copy of n: the node goes to the part own, and its children to the part
   in. The first walk counts the bytes of each part and the second one makes
   the copy, so both take the parts in the same order. */
static pm_node_t *fx_tree_copy(FxCopy *c, const pm_node_t *n, uint32_t own, uint32_t in) {
  const enum pm_node_type kind = PM_NODE_TYPE(n);
  const FxNodeShape *shape = &fx_node_shapes[kind];
  const pm_node_t *body = NULL;   /* the body of a class: its own node stays too, as the frame of the class has it */
  uint32_t part = 0;
  bool stays = false, code = false;
  if (kind == PM_FLIP_FLOP_NODE) c->flip = true;
  if (in != FX_PART_STAYS) switch (kind) {
    case PM_DEF_NODE: {
      pm_def_node_t *d = (pm_def_node_t *)n;
      if (!c->copies && c->s && fx_def_drops(c->s, d)) {
        d->body = NULL;
        d->base.flags |= FX_DEF_DROPPED;
      }
      own = in = FX_PART_STAYS;
      break;
    }
    case PM_POST_EXECUTION_NODE: own = in = FX_PART_STAYS; break;
    case PM_BLOCK_NODE: case PM_LAMBDA_NODE:
      own = FX_PART_STAYS;
      in = part = fx_part_new(c);
      break;
    case PM_CLASS_NODE: stays = true; body = ((const pm_class_node_t *)n)->body; break;
    case PM_MODULE_NODE: stays = true; body = ((const pm_module_node_t *)n)->body; break;
    case PM_SINGLETON_CLASS_NODE: stays = true; body = ((const pm_singleton_class_node_t *)n)->body; break;
    case PM_PROGRAM_NODE: stays = true; body = (const pm_node_t *)((const pm_program_node_t *)n)->statements; break;
    case PM_STATEMENTS_NODE: case PM_WHILE_NODE: case PM_UNTIL_NODE: code = own != FX_PART_STAYS; break;
    default: break;
  }
  if (stays) {
    own = FX_PART_STAYS;
    part = fx_part_new(c);
  }
  const size_t room = fx_side_room(kind) > 0 ? (size_t)fx_side_room(kind) : 0;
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
  c->t.ncodes += code;
  for (const FxNodeField *f = &fx_node_fields[shape->first], *end = f + shape->n; f < end; f++) {
    const void *from = (const char *)n + f->at;
    void *dst = copy ? (char *)copy + f->at : NULL;
    switch (f->kind) {
      case FX_FIELD_NODE: {
        pm_node_t *k;
        memcpy(&k, from, sizeof k);   /* (the field can have the type of one node kind) */
        if (!k) break;
        k = fx_tree_copy(c, k, k == body ? FX_PART_STAYS : in, in);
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
        const uint8_t *bytes = fx_part_bytes(c, own, b->source, b->length);
        if (dst && bytes != b->source)
          *(pm_string_t *)dst = (pm_string_t){ .source = bytes, .length = b->length, .type = PM_STRING_SHARED };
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
  free(t);
}

/* The tree of root, which a parse with the arena a made, in memory that stays.
   With once, the code runs one time: *once tells fx_ran_drop what goes then,
   or is NULL when all of the tree stays. The defs of s stay source text. */
static pm_node_t *fx_tree_keep(const FxArena *a, const pm_node_t *root, FxTree **once, const FxSource *s) {
  FxCopy c = { .arena = a, .s = s };
  const uint32_t in = once ? FX_PART_ONCE : FX_PART_STAYS;
  for (int i = 0; i < FX_PARTS; i++) fx_part_new(&c);
  fx_tree_copy(&c, root, in, in);
  for (uint32_t i = 0; i < c.t.nparts; i++)
    if (c.t.parts[i].size && !(c.t.parts[i].mem = malloc(c.t.parts[i].size))) sp_oom_die();
  if (c.t.ncodes && !(c.t.codes = malloc(sizeof *c.t.codes * c.t.ncodes))) sp_oom_die();
  c.copies = true;
  c.t.nparts = FX_PARTS;
  c.t.ncodes = 0;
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

/* The code of the tree t ran to its end: frees what no code can reach again.
   What can run again is a def, and a block that a Proc has. */
static void fx_tree_ran(FxTree *t) {
  FxPart *parts = t->parts;
  for (uint32_t i = FX_PARTS; i < t->nparts; i++) {
    pm_node_t *n = parts[i].node;
    switch (PM_NODE_TYPE(n)) {
      case PM_BLOCK_NODE:
      case PM_LAMBDA_NODE:
        if (n->flags & FX_BLOCK_KEPT) {
          /* the block stays, with all that is in it */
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
    if (parts[t->codes[i].part].mem) fx_bc_free(t->codes[i].n);
  for (uint32_t i = FX_PART_ONCE; i < t->nparts; i++) free(parts[i].mem);
  fx_tree_free(t);
}
