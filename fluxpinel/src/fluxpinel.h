/* fluxpinel.h -- shared declarations of the Fluxpinel walker.

   Fluxpinel is one TU: main.c includes every other .c file (see fx_tu.c for
   why). This header holds the types that those files share. */

#ifndef FX_H
#define FX_H

#include "fx_tu.h"
#include "prism.h"

/* A builtin method is found by its name, in tests one after the other. Most
   of them fail at the first letter, so the test of it is here, before the
   call. */
static inline __attribute__((always_inline)) int fx_strcmp(const char *a, const char *b) {
  const int d = (int)(unsigned char)a[0] - (int)(unsigned char)b[0];
  return d ? d : (strcmp)(a, b);
}
#undef strcmp
#define strcmp(a, b) fx_strcmp((a), (b))

/* the members of the records are a part of the table of a kernel */
#ifndef FX_KERNEL
#undef FX_EXT_RECORD
#endif

struct FxClass;

/* What a method does when it is called. FX_M_BUILTIN is the builtin
   method of the name, which an entry carries for its visibility only
   (`private :first` in a reopened Array, `private_class_method :new`). */
typedef enum { FX_M_DEF, FX_M_READER, FX_M_WRITER, FX_M_FFI, FX_M_ENTRY, FX_M_EXTM, FX_M_PROC, FX_M_BUILTIN,
               FX_M_UNDEF, FX_M_CEXT, FX_M_DIRECT } FxMethodKind;
/* FX_M_DIRECT: no method of the program, but a builtin one that a call runs directly (cfn: its row in direct.c).
   The cache of a call node has it, and no table of a class */
/* FX_M_CEXT: a C function of an extension that a require loaded (cext.c) */
/* FX_M_EXTM: a method of a class of the kernel, called by name through the
   table of --ext-class (sp_ext_send, host.c) */
/* FX_M_UNDEF: an undef of the name in this class; a lookup that reaches it
   stops with no method, so a method of a superclass stays hidden */

/* The visibility of a method, and the default of a scope for a def. */
enum { FX_VIS_PUBLIC, FX_VIS_PRIVATE, FX_VIS_PROTECTED };

/* Why a call missed, for the words of NoMethodError (fx_no_method). */
enum { FX_MISS_METHOD, FX_MISS_VCALL, FX_MISS_PRIVATE, FX_MISS_PROTECTED, FX_MISS_SUPER };

/* The class id and the slot of the last access of one ivar. An object of
   that class id keeps the ivar at that slot, because a slot never moves.
   A cls_id below FX_CLS_BASE (0 at the start) never hits (FX_IC_HIT). */
typedef struct {
  int cls_id;
  int slot;
} FxIvarCache;

/* The classes and modules around a place of the code, the innermost
   first: the lexical scopes of the place. A constant as a bare name comes
   from each of them. A node never changes, and it stays for the run:
   fx_nest answers one node for one pair of a class and the nodes around
   it. */
typedef struct FxNest {
  struct FxClass *klass;
  const struct FxNest *outer;   /* NULL: the top level is around */
  struct FxNest *next;          /* the next node with klass (FxClass.nests) */
} FxNest;

/* No symbol, in a field that holds one or none. The id 0 is a symbol: in
   the host build it is the first one of the kernel, often a method name. */
#define FX_NO_SYM ((sp_sym)-1)

/* A def of the program, for the methods that its runs make. Most defs of a
   large program never run as a method, so the def is its text alone until
   something reads its node (fx_def_node). It lives to the end. */
typedef struct {
  const uint8_t *at;          /* the text: the first byte of the def in its source */
  uintptr_t tree;             /* the address of its node, with the bit FX_DEF_RESTS when no call used it since the
                                 last full collection; that bit alone while the def is its text */
  uint32_t len : 24;          /* the bytes of the text, for the parse of the def alone */
  int32_t arity : 8;          /* Method#arity, from the first parse of the def; FX_DEF_ASK when only the node tells it */
  unsigned gvar_gen : 28;     /* fx_gvar_alias_gen when matches was computed */
  unsigned matches : 2;       /* whether the body can set $~: 0 not known yet, 1 no, 2 yes */
  unsigned r2k : 1;           /* the ruby2_keywords flag, which every method of the def has, as in CRuby */
  unsigned again : 1;         /* the node went once: the next one stays */
} FxDef;
#define FX_DEF_RESTS ((uintptr_t)1)
#define FX_DEF_ASK (-128)
#define FX_DEF_LEN_MAX 0xffffffu
#define FX_GVAR_GEN_MASK 0xfffffffu   /* the bits of the generation that gvar_gen has */

/* A method of the program. A large program has one for each def, accessor and
   alias, so the fields of a kind share their place, and a symbol takes the
   32 bits that its number needs. */
typedef struct {
  int32_t name;               /* a sp_sym */
  uint8_t kind;               /* FX_M_* */
  uint8_t vis;                /* FX_VIS_* */
  uint8_t plain_params;       /* FX_M_DEF: 1 when the parameters are required ones with plain names and
                                 nothing more, 2 when they are not; 0 not known yet (fx_invoke_at) */
  uint8_t special : 2;        /* the name is one of fx_call_special: 1 no, 2 yes, 0 not known yet */
  uint8_t single : 1;         /* a class method of owner: its entry in the ancestors
                                 is that of the singleton class of owner. An alias
                                 keeps the answer of the method it copies. */
  uint8_t home_single : 1;    /* the method is in the singleton class of home */
  uint8_t data_to_h : 2;      /* an alias of to_h of a Data: FX_DATA_TO_H_ENUM when
                                 the class included Enumerable when the alias was
                                 made, FX_DATA_TO_H_DATA when it did not; 0 otherwise */
  uint8_t bound_mod : 2;      /* FX_M_BUILTIN from a builtin module: FX_BOUND_ENUM calls fx_enum_core_of with
                                 bound=1, FX_BOUND_CMP is Comparable#== (fx_comparable_eq); 0 otherwise */
  struct FxClass *owner;      /* the class or module that defines it */
  int32_t orig;               /* an alias: the name of the method it copies
                                 (Method#original_name); FX_NO_SYM for a method of its own name */
  int defn;                   /* the number of the definition, which an alias shares: two Methods with
                                 one number are == (FxMethodValue.defn) */
  const struct FxClass *home; /* an alias of a method of another class, or its copy with another visibility:
                                 the class that has it */
  union {
    struct {                  /* FX_M_DEF */
      FxDef *def;             /* shared by the copies of the method */
      struct FxClass *lexical;   /* the cref where the def is written, for the constants of the body; NULL
                                    for owner */
      const FxNest *nest;     /* the lexical scopes where the def is written; NULL for those of lexical
                                 (fx_frame_nest) */
    };
    struct {                  /* FX_M_READER, FX_M_WRITER */
      int32_t ivar;           /* "@name" */
      FxIvarCache ic;         /* the slot of ivar */
    };
    struct {
      void *cfn;              /* FX_M_CEXT: the C function */
      int argc;               /* FX_M_EXTM: the arity of the row of the table; FX_M_CEXT: the arity that
                                 rb_define_method gave (-1 argc and argv, -2 an Array) */
      int entry;              /* FX_M_ENTRY: the row of fx_kernel_entries (host.c). FX_M_EXTM: 1 + the class id
                                 of the kernel for a builtin module that it opens again, else 0 */
    };
    struct FxFfi *ffi;        /* FX_M_FFI: what ffi_func and its kin declared */
    void *proc;               /* FX_M_PROC: the FxProc of define_method; L.procs or the procs of a singleton class
                                 root it. A free FxMethod: the next one (fx_method_free) */
    int32_t builtin;          /* FX_M_BUILTIN: the builtin method that the entry calls
                                 (an alias of one); FX_NO_SYM for the method of its own name */
  };
} FxMethod;

#define FX_DATA_TO_H_DATA 1
#define FX_DATA_TO_H_ENUM 2
#define FX_BOUND_ENUM 1
#define FX_BOUND_CMP 2

typedef struct {
  FxMethod **items;
  int n, cap;
} FxMethodTable;

typedef struct {
  sp_sym name;
  sp_RbVal value;         /* marked by the globals hook */
  const char *autoload;   /* the file that defines it, until a read loads it */
  struct FxLoading *loading;   /* while the file of the autoload runs, else NULL */
  const uint8_t *at;      /* the start of the node that ran when the constant was made, or NULL
                             (Module#const_source_location) */
  uint8_t internal;       /* preloaded runtime constant: loads without Ruby Kernel#require,
                             and stays marked once its file defines it */
  uint8_t priv;           /* private_constant */
  uint8_t provided;       /* the feature was provided when the autoload was set: a module of the name is a new one */
} FxConst;

/* An autoload whose file runs. The loading fiber holds lock, and reads the
   constant that the file defines here; for another thread the autoload is
   still pending until the file has run. */
typedef struct FxLoading {
  struct FxLoading *next;
  struct FxClass *of;         /* the class or module of the constant */
  sp_mutex *lock;
  unsigned long long fiber;   /* the loading one (fx_load_mine) */
  const char *path;           /* the autoload's path, for the loading fiber */
  char *real;                 /* the file that its require found, NULL until then */
  uint8_t defined;
  uint8_t again;              /* autoload was called again with the path: none for autoload? */
  uint8_t copied;             /* a dup or clone copied this loading entry */
  FxConst c;
} FxLoading;

/* One place in the ancestors of a class or a module. The entries of a
   class are a list: the class, the modules that it prepends, the class
   again as the entry with its methods (its origin, there only once it
   prepends a module), and the modules that it includes. The list of a
   class goes on with that of its superclass (fx_entry_up).

   An include or a prepend puts the entries of the module in the list at
   that time, and an entry then keeps its place, as an iclass of CRuby
   does. So a module can be in the ancestors two times, and a super goes
   on from the entry where its method was found. */
typedef struct FxEntry {
  struct FxClass *mod;      /* the class or module that the entry stands for */
  struct FxEntry *next;     /* the next entry of the same holder; NULL at the end */
  struct FxEntry *origin;   /* the entry with the methods of mod: the entry
                                 itself, or the one after the modules that mod
                                 prepends */
  struct FxClass *holder;   /* the class or module whose list has the entry */
  unsigned born;              /* fx_methods_gen when the entry was made: a frame
                                 of an older lookup did not see it (fx_find_super) */
  unsigned char bare;         /* the entry before the prepended modules of mod: it
                                 has no method and is not among the ancestors */
  unsigned char is_origin;    /* an entry that the origin of another one names */
} FxEntry;

/* What few classes have. A class with none of it points to fx_class_plain,
   so a read needs no test; a write goes through fx_class_more. */
typedef struct {
  sp_sym *members;                  /* the members of a record class (FxClass.record) */
  int nmembers;
  int keyword_init;                 /* Struct keyword_init: 1 true, -1 false, 0 nil */
  const void *ext_rec;              /* a Struct or a Data class of the kernel: its
                                       sp_ext_record (host.c), with members and nmembers
                                       above. record stays 0: an object of it is no
                                       FxObject, and new is the kernel's */
  void *native_ctor;                /* the native_new binding (an FxFfi) the class registered, which allocate uses
                                       whatever the program does with the public new */
  void *cext_alloc;                 /* rb_define_alloc_func: the C allocator of an instance */
  FxConst *cvars;                   /* the class variables (@@x) of this class */
  int ncvars, cvars_cap;
  struct FxClass *refined;          /* a refinement (refine C in a module): the class
                                       C that it refines; super is C */
  struct FxClass **refines;         /* a module: its refinements, in refine order */
  int nrefines, refines_cap;
  struct FxClass *mod_class;        /* for an instance of a Module subclass: its class; NULL otherwise */
  struct FxClass *wrapof;           /* the singleton class of the self of a wrapped load: its wrap module */
  /* the singleton class of an object (fx_singleton_of), which goes with it: */
  sp_RbVal of;                      /* the object, not kept alive by this; nil once it is freed */
  void **procs;                     /* the Procs of its methods (FxMethod.proc), instead of L.procs */
  int nprocs, procs_cap;
  const struct FxClass *scope;      /* that of another object, whose body has the def of a method of this one: it
                                       stays as long as this one (fx_scope_keep) */
  struct FxClass *next_dead;        /* the next class whose object is freed, or whose memory waits for a new one */
  const char **old_names;           /* the names it had before name, which an exception
                                       built under one carries (fx_class_named_any) */
  int nold_names;
  int kernel_box;                   /* the id that boxes an instance of a class of the kernel under Array, Hash,
                                       String, Range or Time; 0 until one is seen (fx_hook_bsub_cls) */
  char mask_key[24];                /* a class of the program's key of a Thread.handle_interrupt
                                       mask, "" until one names the class (fx_class_key) */
} FxClassMore;

/* A class or a module. A builtin class (Integer, Object, ...) gets one
   too, on first use, so that a program can reopen it and so that constant
   lookup and is_a? see one hierarchy. A large program has about ten thousand
   of them, with the singleton classes, so a field that few classes need goes
   to FxClassMore. */
typedef struct FxClass {
  int cls_id;                       /* the runtime id: builtin < 0, Fluxpinel >= FX_CLS_BASE */
  int inst_id;                      /* the id that an instance carries: cls_id for a Fluxpinel
                                       class; an alias >= FX_CLS_BASE for Object */
  const char *name;                 /* "A::B" */
  uint64_t uid;                     /* its number in the lookup caches (fx_class_changed) */
  FxClassMore *x;                   /* the rest, never NULL */
  struct FxClass *super;            /* NULL for BasicObject and for a module */
  struct FxClass *lexical;          /* the class or module around the first body: the
                                       lexical scope of a frame that has no nest of
                                       its own (fx_frame_nest) */
  struct FxClass *attached;         /* the singleton class of a class M (fx_meta_of): M,
                                       whose smethods are the methods of this class */
  struct FxClass *meta;             /* the singleton class of this class, once asked */
  FxNest *nests;                    /* the nodes of fx_nest with this class */
  struct FxEntry *chain;            /* the first entry of the class: the ancestors
                                       (fx_anc_first) and the method lookup */
  struct FxEntry **uses;            /* a module: its entries in the lists of the
                                       classes and modules that have it, for an
                                       include or a prepend into it afterwards */
  int nuses, uses_cap;
  FxMethodTable methods;            /* instance methods */
  FxMethodTable smethods;           /* singleton methods (class methods) */
  FxConst *consts;
  int nconsts, consts_cap;
  sp_sym *ivars;                    /* the slot names of an instance */
  int nivars, ivars_cap;
  FxMethod *new_init;               /* the initialize of the program, or NULL */
  uint8_t iv_fit;                   /* the slots that a new instance gets (fx_iv_fit); 0 before the first one */
  uint8_t iv_want;                  /* those that the last instance used that had too few */
  uint8_t iv_seen, iv_short;        /* the instances, and those with too few (fx_iv_learn) */
  unsigned new_gen;                 /* fx_lookup_gen when `new` with a count of arguments of new_argcs (a
                                       bit for each) and no block was found to be the plain one:
                                       fx_new_alloc, then new_init (fx_new_plain); fx_new_ready asks it */
  uint32_t new_argcs;
  unsigned eqq_gen;                 /* fx_lookup_gen when k === x was found to be the plain one: fx_is_a (fx_eqq_ready) */
  unsigned unlinked;                /* the last fx_singletons_unlink that went through uses */
  sp_RbVal ivar_obj;                /* the hidden object with the ivars of the class value; nil for none */
  int name_walk;                    /* the fx_name_nested walk that renamed it last */
  unsigned direct_gen;              /* fx_lookup_gen when direct_where was found (fx_direct_where) */
  uint16_t direct_where;            /* the kind of its instances for the rows of direct.c */
  uint8_t exc_plain;                /* an exception class (fx_exc_plain): 1 yes, 2 no, 0 not asked yet */
  uint8_t is_module;
  uint8_t by_program;               /* a class or module statement, or Class.new and its kin, of the program made it */
  uint8_t qkind;                    /* 0 not known yet, 1 no runtime class to hold among the ancestors, else
                                       the kind of a subclass of one (fx_queue_kind) */
  uint8_t tmpname;                  /* anon, and set_temporary_name or a constant of an
                                       anonymous module gave it the name */
  uint8_t anon;                     /* made by Class.new or Struct.new and not yet
                                       assigned to a constant: name is "#<Class:0x...>" */
  uint8_t record;                   /* a class that Struct.new or Data.define made:
                                       FX_REC_STRUCT or FX_REC_DATA, else 0 */
  uint8_t frozen;                   /* the class value is frozen (C.freeze) */
  uint8_t native;                   /* a native class of a package (native_struct) or its
                                       subclass: an instance is a C struct of the package,
                                       not a FxObject, and keeps its ivars in sp_bivar */
  uint8_t native_sub;               /* native_subclass: the class may be subclassed in Ruby */
  uint8_t singleton;                /* a singleton class, of an object or of a class */
  uint8_t pinned;                   /* of an object: something else names the class from C, so the object and the
                                       class stay */
  uint8_t fast;                     /* of an object: counted in fx_fast_singletons */
  uint8_t under;                    /* a singleton class that is the superclass of another one */
  uint8_t cext;                     /* an instance can wrap a C pointer of an extension (cext.c) */
  uint8_t cext_noalloc;             /* rb_undef_alloc_func: allocate is a TypeError */
  uint8_t new_bsub;                 /* whether that `new` of new_gen makes an Array, Hash, String or Time (fx_new_alloc) */
  uint8_t sites;                    /* compiled code: 1 when the lookup of a call goes through the class, 2 for the class of a
                                       receiver (js_root, jit.c) */
} FxClass;

static FxClassMore *fx_class_more(FxClass *k);   /* object.c */

#define FX_REC_STRUCT 1
#define FX_REC_DATA 2

/* The slot of an ivar that remove_instance_variable took, or that no write
   has made yet: a nil whose class id says so, since the objects of a class
   share its slots. A read answers nil for it; instance_variables,
   instance_variable_defined?, inspect and Marshal pass it over. */
#define FX_IVAR_GONE 1
static inline int fx_ivar_gone(sp_RbVal v) { return v.tag == SP_TAG_NIL && v.cls_id == FX_IVAR_GONE; }
static inline sp_RbVal fx_ivar_none(void) {
  sp_RbVal v = sp_box_nil();
  v.cls_id = FX_IVAR_GONE;
  return v;
}

/* An instance of a Fluxpinel class. It starts like a spinel object (cls_id
   first), so the runtime reads its class id as it reads an AOT object's. The
   slots of its ivars stand right after it (fx_iv): slot i holds the ivar
   cls->ivars[i]. There are as many as the instances before this one used
   (FxClass.iv_fit), and one at least. An object that needs more, or that got
   its ivars in another order than that of the slots, has a second block
   (FxIvMore), whose address takes the place of its last slot. */
typedef struct {
  _Alignas(sp_RbVal) sp_int cls_id;
  uint16_t cap;            /* the slots after the object */
  uint16_t more;           /* 1: slot cap is the address of the FxIvMore, which has the slots from cap on */
  uint32_t len;            /* the last slot with an ivar, plus 1 */
} FxObject;

/* The second block, a payload that fx_obj_fin frees: the slots, then the
   order of the writes as nord numbers of slots. nord is 0 for an object whose
   order is that of the slots. */
typedef struct {
  _Alignas(sp_RbVal) uint32_t cap;
  uint32_t nord, ord_cap;
} FxIvMore;

static inline sp_RbVal *fx_iv(const FxObject *o) { return (sp_RbVal *)(void *)((char *)(uintptr_t)o + sizeof *o); }
static inline FxIvMore *fx_iv_more(const FxObject *o) { return *(FxIvMore **)(void *)(fx_iv(o) + o->cap); }
static inline sp_RbVal *fx_more_iv(FxIvMore *m) { return (sp_RbVal *)(void *)((char *)m + sizeof *m); }
static inline uint32_t *fx_more_ord(FxIvMore *m) { return (uint32_t *)(void *)(fx_more_iv(m) + m->cap); }

/* The place of a slot, or NULL for one that the object has no room for. */
static inline sp_RbVal *fx_iv_ref(const FxObject *o, uint32_t slot) {
  if (SP_LIKELY(slot < o->cap)) return fx_iv(o) + slot;
  if (!o->more || slot - o->cap >= fx_iv_more(o)->cap) return NULL;
  return fx_more_iv(fx_iv_more(o)) + (slot - o->cap);
}
/* For compiled code: how many bytes after o, an object of the program, a slot
   lies, or -1 when it does not lie in the object. The number of a slot is the
   same for all instances of a class id, for good (FxClass.ivars only grows),
   and the bytes follow from that number alone. But two instances can differ in
   cap: so code for one slot compares the class id of the box and then slot
   with o->cap, again after each call, since a write of another ivar can take
   one from cap (fx_iv_grow). It reads fx_ivar_gone as nil. It can write over
   an ivar that is there, past sp_gc_is_frozen and sp_gc_wb, and leaves the
   first write of one to fx_ivar_set_c, which counts it in len. */
static inline int fx_iv_offset(const FxObject *o, uint32_t slot) {
  return slot < o->cap ? (int)(sizeof *o + sizeof(sp_RbVal) * slot) : -1;
}
/* What a slot holds: fx_ivar_gone for no ivar. */
static inline sp_RbVal fx_iv_at(const FxObject *o, uint32_t slot) {
  const sp_RbVal *p = fx_iv_ref(o, slot);
  return p ? *p : fx_ivar_none();
}
/* The ivars in the order of their writes: for j from 0 to fx_iv_n(o) - 1,
   fx_iv_nth is the slot, or -1 where an ivar is gone. A call of the program
   between two steps can change the object, and the numbers stay in range. */
static inline int fx_iv_n(const FxObject *o) {
  return o->more && fx_iv_more(o)->nord ? (int)fx_iv_more(o)->nord : (int)o->len;
}
static inline int fx_iv_nth(const FxObject *o, int j) {
  if (j >= fx_iv_n(o)) return -1;
  if (o->more && fx_iv_more(o)->nord) j = (int)fx_more_ord(fx_iv_more(o))[j];
  return fx_ivar_gone(fx_iv_at(o, (uint32_t)j)) ? -1 : j;
}

/* a separator of the segments of a path: "\" too on Windows */
#ifdef _WIN32
#define FX_IS_DIR_SEP(c) ((c) == '/' || (c) == '\\')
#else
#define FX_IS_DIR_SEP(c) ((c) == '/')
#endif

/* The length of the root of an absolute path: 1 for "/"; 0 for a relative
   path. On Windows, the roots of the runtime's File.expand_path (a
   drive's "C:/", a share's "//server/share/", see sp_file_path_root_len),
   and 1 for "\" too (the root of the current drive). */
static inline size_t fx_path_root_len(const char *p) {
#ifdef _WIN32
  size_t n = sp_file_path_root_len(p);
  return n ? n : p[0] == '\\';
#else
  return p[0] == '/';
#endif
}
#define fx_path_abs(p) (fx_path_root_len(p) > 0)
/* The length of a root (rl, from fx_path_root_len) as a path that is only
   the root spells it: "//server/share" with no separator after it, as
   File.expand_path does. */
static inline size_t fx_path_root_shown(const char *p, size_t rl) {
#ifdef _WIN32
  return sp_file_path_root_shown(p, rl);
#else
  (void)p;
  return rl;
#endif
}

/* "./x" or "../x": a path from the working directory, which a require
   does not look for in $LOAD_PATH. ".\x" and "..\x" too on Windows, as in
   CRuby. */
static inline int fx_path_explicit_rel(const char *p) {
  return p[0] == '.' && (FX_IS_DIR_SEP(p[1]) || (p[1] == '.' && FX_IS_DIR_SEP(p[2])));
}

/* The separator of a list of paths (RUBYLIB, GEM_PATH, PATH and the lists
   of the build): File::PATH_SEPARATOR, ";" on Windows, where ":" is in a
   drive path. */
#ifdef _WIN32
#define FX_PATH_SEP ';'
#define FX_PATH_SEP_S ";"
#else
#define FX_PATH_SEP ':'
#define FX_PATH_SEP_S ":"
#endif

struct FxFrame;

/* The frames of one fiber that are live, outermost first, by serial. Each
   fiber that runs walker code has its own, since fibers interleave their
   frames. The memory of a stack is never freed, since a block may still name
   it: once its fiber is, the stack serves another one. No frame there has
   the serial of the block, so the block finds its home ended. */
/* What a backtrace says of a frame (fx_bt_build). A frame has it itself,
   and a raise unwinds the C stack where the frames live before a handler can
   read them: ahead of the jump the frames that go leave it in the record of
   their depth (fx_frames_drop). fx_tr answers it in either case. */
enum { FX_TR_TOP, FX_TR_METHOD, FX_TR_BLOCK, FX_TR_CLASS, FX_TR_MODULE, FX_TR_SCLASS, FX_TR_BUILTIN };
typedef struct {
  const pm_node_t *at;            /* the statement or call under evaluation; that of
                                     the frame below for a builtin method */
  const pm_node_t *body;          /* the def or block node, for a frame before its
                                     first statement */
  const FxMethod *method;         /* a method frame, or the method of a block */
  const char *cls;                /* a class or module body: its name; a builtin
                                     method: the builtin class of its receiver */
  const char *bname;              /* a builtin method: its name */
  uint8_t kind;                   /* FX_TR_* */
  uint8_t singleton;              /* the method runs on a class: "A.m", not "A#m" */
  uint8_t levels;                 /* a block: how many blocks deep in its method */
  uint8_t scope;                  /* a block: the kind of the frame around its blocks
                                     (FX_TR_CLASS with the name in cls, ...) */
} FxTrace;
/* The frame at a depth, NULL for a builtin method and for one that a jump dropped, and its serial, 0 then. */
typedef struct { struct FxFrame *f; uint64_t serial; } FxFrameAt;

/* What a trace that outlives its frames keeps of a FxTrace: the place in the source and not the node, which
   goes with the statements of a file that has run (fx_ran_drop). */
typedef struct {
  const uint8_t *at;              /* where the line is; NULL for a frame with no node */
  const FxMethod *method;
  const char *cls, *bname;
  uint8_t kind, singleton, levels, scope;
} FxBtFrame;

/* The frames that a raise unwinds, the outermost first. The lines of the backtrace and the Locations are made of
   them only when they are read (fx_exc_backtrace, fx_bt_locations), so a raise makes one object. It is boxed to
   live in the exception. */
typedef struct {
  sp_int cls_id;
  int depth;
  FxBtFrame tr[];
} FxBtFrames;

/* A C function of an extension that runs (cext.c): what rb_call_super,
   rb_block_given_p and rb_scan_args ask of its call. */
typedef struct FxCextFrame {
  const FxMethod *m;
  const struct FxEntry *at;
  unsigned gen;
  sp_RbVal self;
  const struct FxBlock *blk;
  int kw;
  struct FxCextFrame *outer;
} FxCextFrame;

/* a Time <=> b that asked b <=> Time, innermost first (fx_time_invcmp) */
typedef struct FxInvCmp { const void *a, *b; struct FxInvCmp *prev; } FxInvCmp;
sp_RbVal fx_invcmp(sp_RbVal r, sp_RbVal v);

typedef struct FxFrameStack {
  const void *fiber;              /* the sp_Fiber that runs these frames */
  FxFrameAt *fr;                  /* by depth */
  FxTrace *tr;                    /* the same, for a builtin method and for a frame that a jump dropped */
  int depth, cap;
  int bop_depth, bop_answered;    /* the shadow trace of fx_builtin_call */
  FxInvCmp *invcmp;
  const void *plain[2];           /* the receiver and the argument that a super operator reads as plain values */
  int in_bt_raise;                /* a raise runs the backtrace or set_backtrace of the program (fx_bt_raise) */
  int sig_held;                   /* and holds signals for it (fx_sig_hold) */
  int deferred;                   /* and holds a Thread#raise or a kill (fx_defer_hold) */
  int in_tp;                      /* the block of a TracePoint runs: no event (trace.c) */
  FxCextFrame *cext;              /* the innermost C function of an extension that runs */
  uint8_t own;                    /* fiber is a Fiber of the collector, and the stack goes with it (fx_fs_drop) */
  struct FxFrameStack *next_free;
  int mm_why;                     /* the current fiber's last miss (FX_MISS_*) */
  int asking;                     /* a to_path of $LOAD_PATH runs (fx_load_path_as) */
  const FxClass *const_private_ref; /* scope whose const_missing runs for a private constant */
} FxFrameStack;

/* A block that a call passes: a block literal, a lambda, `&:sym` or the
   block of a Proc. A block literal lives in the C frame of its call. */
typedef struct FxBlock {
  const pm_node_t *node;          /* a block or a lambda node; NULL for &:sym */
  struct FxFrame *home;         /* the frame where the block was written */
  uint64_t serial;                /* home->serial then */
  FxFrameStack *fs;             /* the frame stack of home */
  const struct FxBlock *site;   /* the call that break leaves; NULL for none */
  uint64_t call;                  /* the serial of that call; the call runs while
                                     fs->fr[depth].f->call == call */
  int depth;                      /* home->depth; the home is live while
                                     fs->fr[depth].serial == serial */
  int sym : 31;                   /* &:sym, a sp_sym (int: both share one word with every compiler) */
  unsigned lambda : 1;
  struct sp_re_home_box *re_home; /* sp_re_home() where the block was written ($~) */
  void *proc;                     /* the FxProc that carries the block, or NULL */
  /* a block of C: a yield calls cfn(ctx, argc, argv). It stops the call
     that it was given to with fx_cblock_stop. */
  sp_RbVal (*cfn)(void *ctx, int argc, sp_RbVal *argv);
  void *ctx;                      /* of cfn; for a block literal the holder of fx_make_block */
} FxBlock;

/* A Proc value. It starts with a spinel sp_Proc, so that the runtime reads
   the fields that it knows (lambda?, frozen?). Fluxpinel answers a call of
   a Proc in a script itself. The runtime and native code call the Proc
   through fn, which comes back into the walker (fx_proc_fn of walk.c). */
typedef struct {
  sp_Proc p;
  FxBlock b;
} FxProc;
static FxProc *fx_own_block;   /* what a block parameter with no Proc holds (fx_block_stays, walk.c) */
/* A big program keeps tens of thousands of them. With the header of the
   collector this is a slot of 240 bytes, and past 256 the next one is 320. */
_Static_assert(sizeof(void *) != 8 || sizeof(sp_gc_hdr) + sizeof(FxProc) <= 240, "a Proc left its slot size");

/* A Method value (obj.method(:name)), or an UnboundMethod
   (Mod.instance_method(:name), Method#unbind) when bm.unbound is set. It
   starts with a spinel sp_BoundMethod, so that the runtime hashes and
   compares it by the receiver and the definition (or the name of a
   builtin method), as a Hash key needs, and
   names its class. Its fn is 0: Fluxpinel answers every call. m is the
   method of the program that the name found, or NULL for a builtin
   method, which a call sends by name. */
typedef struct {
  sp_BoundMethod bm;
  sp_MethodDef defn;      /* that of m, for bm.definition: the runtime compares the numbers in it */
  sp_RbVal recv;          /* nil when unbound */
  const FxMethod *m;
  const struct FxEntry *at; /* the entry of the ancestors where method() found m:
                               a super in m goes on after it; NULL for none */
  sp_sym name;
  const FxClass *klass;   /* unbound: the class or module that gave it */
  const FxClass *bowner;  /* a builtin method: the owner that the lookup found when the value was made, or NULL */
  int sing;               /* a class method of klass (def self.name): only klass and its subclasses take it */
  unsigned char waiter_pid; /* unbound Method#unbind of a Process.detach waiter's #pid */
  int own_init;       /* an initialize that CRuby has below the owner found here (fx_init_below) */
  FxProc *proc;           /* the Proc of to_proc and of `&m`, made at the first */
} FxMethodValue;

/* The local variables and the context of one scope: the program, a class
   body, a method call or a block call. locals[i] holds the variable
   names->ids[i]; each slot is a GC root. */
/* (fx_frame_init sets every field: a new one goes there too) */
typedef struct FxFrame {
  /* Compiled code makes a frame with moves of 16 bytes (jf_frame of jit.c): the first four words are zero at the start,
     and the words from cref to flips come from a record that the method has (JHead). */
  uint64_t env_is;            /* the head of env as a slot of the roots: with it, env is one behind the slots */
  struct FxEnv *env;          /* a frame on the C stack: its heap copy, once a
                                 Proc keeps it; a GC root */
  const pm_node_t *at;        /* the statement or call under evaluation, for a backtrace */
  union {
    uint64_t call;            /* the serial of the call of the frame that has a
                                 block literal now (FxBlock.call); 0 for none */
    struct FxFrame *stack;    /* the frame of a FxEnv: that on the C stack; valid while it is live */
  };
  sp_RbVal self;              /* rooted by the caller */
  FxClass *cref;              /* the lexical class: def target and constant scope */
  const FxNest *nest;         /* the lexical scopes, cref first: the scopes of a
                                 bare constant, of a class variable and of
                                 Module.nesting. NULL: the top level for a cref
                                 of Object, else the scopes that the classes
                                 keep (fx_frame_nest) */
  const pm_constant_id_list_t *names;
  struct FxFrame *parent;     /* a block frame: the frame of the enclosing scope */
  const FxMethod *method;     /* the running method, for super; NULL outside one */
  const FxEntry *entry;       /* the entry of the ancestors where a super found
                                 the method; NULL for a method of a call, whose
                                 entry is the first one of its owner that was
                                 there at the call (gen) */
  /* what a backtrace says of the frame (FxTrace). bt_scope, bt_single and the method or the name are those of the scope
     that the label of a block written here tells */
  union {
    const FxMethod *bt_method;   /* bt_scope is FX_TR_METHOD */
    const char *bt_cls;          /* or another one */
  };
  const pm_node_t *bt_node;   /* the def, the block or the body of a class */
  uint8_t singleton_defs;     /* 1: inside class << self; 2: after module_function;
                                 3: instance_eval of an object, whose singleton
                                 methods Fluxpinel does not model; 4: instance_eval
                                 of a class, where only a def is a class method */
  uint8_t vis;                /* the default visibility of a def here (FX_VIS_*): a
                                 block frame uses that of its scope (fx_vis_frame) */
  uint8_t lambda;             /* a lambda frame: return leaves it */
  uint8_t anon_params;        /* the parameters take an anonymous rest, which is bound after the defaults */
  uint8_t heap : 1;           /* the frame of a FxEnv */
  uint8_t eval_top : 1;       /* the first frame of an eval, which has its own flip-flops */
  uint8_t vis_scope : 1;      /* a block frame with a scope of its own: a class
                                 body of Class.new, or a define_method body */
  uint8_t bt_scope;           /* the kind of the scope (FX_TR_*) */
  uint8_t bt_single;          /* its method runs on a class */
  uint8_t bt_levels;          /* how many blocks deep in it; 0 for the scope itself */
  uint64_t flips;             /* the flip-flops that are on, in the frame of a method or of an eval (fx_flip_flop) */
  sp_RbVal *locals;
  sp_RbVal *it;               /* the slot of `it` (a rooted slot after the locals), then those of the anonymous *rest and
                                 **kwrest (fx_anon), also what `...` takes */
  const FxBlock *block;       /* the block of the method, for yield; NULL for none */
  FxClass *definee;           /* the def target when it is not cref: the class of
                                 class_eval or instance_eval; NULL for cref */
  FxFrameStack *fs;           /* the frame stack of the fiber that runs it */
  uint64_t serial;            /* unique to this frame, for FxBlock.serial */
  unsigned gen;               /* fx_methods_gen at the call of the method */
  int depth;                  /* the index of this frame in its frame stack */
  union {
    int roots;                /* the count of the roots of the runtime ahead of those of the frame (fx_frames_drop) */
    uint32_t nslots;          /* the frame of a FxEnv: its slots */
  };
} FxFrame;
#define FX_ENV_IS ((uint64_t)SP_TAG_OBJ | (uint64_t)SP_BUILTIN_OBJECT << 32)   /* (as SP_GC_SLOT_PTR) */
static inline sp_RbVal *fx_anon(const FxFrame *f) { return f->it + 1; }   /* [0]: anonymous *rest, [1]: anonymous **kwrest */

/* A frame that a Proc keeps, on the heap, since the Proc can outlive the
   scope. The frame on the C stack moves its slots here when the first Proc
   takes it, and runs on with them, so both see one set of variables. */
typedef struct FxEnv {
  FxFrame frame;            /* first: a pointer to the frame is one to the env */
  sp_RbVal slots[];           /* the locals, then `it` and the two anonymous slots where one holds something */
} FxEnv;

/* A pending jump out of the statement under evaluation. A break in a
   block becomes FX_CTL_BREAK_BLOCK at the block boundary; it ends the
   call that passed the block (L.ctl_target). A return ends the frame
   L.ctl_target. A redo runs the body of the loop or the block again. */
typedef enum {
  FX_CTL_NONE, FX_CTL_RETURN, FX_CTL_BREAK, FX_CTL_NEXT, FX_CTL_BREAK_BLOCK, FX_CTL_RETRY, FX_CTL_REDO
} FxCtl;

/* A source file that Fluxpinel parsed: the main program or a file that
   require_relative loaded. Its AST and the addresses of its bytes live until
   the end, since methods keep its nodes. The parser is gone after the parse. */
typedef struct FxSource {
  const char *path;          /* as given for the main program; real path otherwise */
  const char *real;          /* the real path, by which a file loads once */
  const uint8_t *start, *end;   /* the place of its bytes, to find the file of a node. The bytes can be packed:
                                read them after fx_text_need only (text.c) */
  struct FxText *text;       /* the text that holds them */
  struct FxSource *before;   /* the source ahead of it in the first of its pages (fx_source_at) */
  const pm_encoding_t *encoding;
  pm_node_t *root;
  struct FxTree *tree;       /* what of the tree goes when a require ran the file (fx_ran_drop), else NULL */
  int32_t start_line;
  int8_t frozen_literals;    /* PM_OPTIONS_FROZEN_STRING_LITERAL_*: the option, or the comment of the file */
  uint8_t cut;               /* the bytes of the code that cannot run again are zero (fx_text_keep) */
  uint8_t kept;              /* something holds a node outside the defs and the blocks that Procs carry:
                                the tree stays (fx_ran_drop) */
  uint8_t of_kernel;         /* its defs are the kernel's own (fx_redefines_compiled): 1 a text the kernel
                                handed over with Fluxpinel.eval_with, 2 a file the kernel was compiled
                                from, 3 neither, 0 not asked yet */
  uint8_t file;              /* the text is a file's: an error in it has the mark under its
                                source (fx_mark_text), as error_highlight reads a file back */
  uint8_t loaded;            /* 1: a require runs it now; 2: a require ran it, and it is loaded
                                while $LOADED_FEATURES names its real path (fx_source_held).
                                3: a library CRuby has before the program, loaded while the list
                                was frozen. A file that raised is not loaded. */
  sp_mutex *lock;            /* held by the fiber whose require runs the file, else NULL */
  unsigned long long fiber;  /* that fiber, while lock is set (fx_load_mine) */
  struct {                   /* the refinements that `using` made active in this
                                file, newest last: a call at a byte in
                                [from, to) sees r */
    FxClass *r;
    const uint8_t *from, *to;
  } *using;
  int nusing, using_cap;
  size_t nlines;             /* the count of the bytes that say where its lines are, */
  uint32_t nmarks;           /* and of the marks in them: both follow the struct (fx_line_count) */
} FxSource;

/* A piece of a source, [from, to) */
typedef struct { const uint8_t *from, *to; } FxPlace;

/* The operators that the walker computes for two numbers itself (fx_num_op),
   and Array#[]. FX_OP_OTHER is any other name. */
#define FX_LEAN_ARGS 3
enum { FX_CM_NEW, FX_CM_SEEN, FX_CM_OTHER, FX_CM_MISSING, FX_CM_KERNEL };
enum { FX_OP_NONE, FX_OP_ADD, FX_OP_SUB, FX_OP_MUL, FX_OP_DIV, FX_OP_MOD, FX_OP_LT, FX_OP_LE, FX_OP_GT, FX_OP_GE,
       FX_OP_EQ, FX_OP_NE, FX_OP_AND, FX_OP_OR, FX_OP_XOR, FX_OP_SHL, FX_OP_SHR, FX_OP_AREF, FX_OP_OTHER };

/* The record of a prism node (docs/side-table.md). A node kind that keeps
   fields adds them to the union. Only the case of the walker for that kind
   reads or writes the field, so the case makes sure of the kind.

   The record lies over the start of the node: its last 8 bytes are the kind
   and the flags of the node, which a record leaves alone, and node_id, which
   only prism needs. The 16 bytes before the node are there for a kind whose
   record needs them (fx_side_room): the copy of a tree makes the room
   (tree.c), so a node that has a record is one of such a copy. */

/* The record of a call node: the shape of its arguments, and the method
   that the last call on an object of the program found. */
typedef struct {
  union {
    FxMethod *m;        /* the method of cls_id, or NULL */
    uint64_t m_room;    /* (a pointer of 32 bits has the same room) */
  };
  int cls_id;           /* the class id of the last object of the program that
                           the call took as its receiver or self */
  unsigned gen;         /* fx_lookup_gen of the lookup; 0 never hits */
  uint32_t node;        /* the kind and the flags of the node */
  uint8_t ready : 1;    /* the bits after it are set, but on_class */
  uint8_t dyn : 1;      /* fx_args_dynamic of the arguments */
  uint8_t fwd : 1;      /* fx_has_forwarding of the arguments */
  uint8_t lean : 1;     /* the call takes fx_call_lean: a fixed count of at most FX_LEAN_ARGS
                           arguments, with no keywords, no block and no `&.`,
                           and a name that is not special */
  uint8_t special : 1;  /* the name is one that fx_call answers from the frame of
                           the call (fx_call_special): any other name skips
                           those arms */
  uint8_t on_class : 1; /* cls_id is the class that is the receiver itself, and
                           m its singleton method (fx_call_on_class) */
  uint8_t read : 1;     /* a lean call with a receiver and no argument (fx_call_read) */
  uint8_t kwf : 1;      /* the last argument is keywords that need no Hash (fx_kw_flat) */
  uint8_t op : 5;       /* the operator of a lean call with a receiver and one
                           argument (FX_OP_*), or 0 */
  uint8_t miss : 3;     /* what the name is with m NULL (FX_CM_*, fx_miss_kind) */
  uint16_t no_using;    /* L.nusing when no refinement was active at the call:
                           the call skips the refinements while L.nusing is
                           the same; 0 never hits */
} FxCallCache;

/* The record of the keywords of a call (fx_kw_map), before the node of the keywords, or of the super with none written */
#define FX_KW_MAX 19
typedef struct {
  uint32_t of;      /* the parameter list that the last call bound: FxShape.id */
  uint8_t ok;       /* it takes exactly these keywords, and map has their places */
  uint8_t map[FX_KW_MAX];
} FxKwMap;

typedef union {
  FxCallCache call;     /* a call node */
  struct {
    uint64_t call_room; /* only a call has these 8 bytes before the node */
    union {             /* and these 8 */
      FxIvarCache ivar; /* a node of @x: read, write, op-write, target */
      struct mrb_regexp_pattern *re;   /* a Regexp literal: its pattern (fx_re_literal); NULL for none yet */
      sp_String *lit;   /* a String literal: its frozen String, that fx_lits keeps; NULL for none yet */
      uint8_t local_op; /* the operator of an operator write of a local variable (fx_op_of) */
      struct FxShape *shape;   /* the parameters of a def or a block (fx_shape_of) */
      struct {
        unsigned gen;   /* a global variable: fx_gvar_alias_gen + 1 when at was found (fx_gvar_kept) */
        int at;         /* its index in L.globals, or -1 for a name that the interpreter answers */
      } gvar;
      uint64_t room;
    };
    uint32_t node;      /* the kind and the flags of the node */
    union {             /* the node_id of prism */
      uint32_t local;   /* a read, a write or an operator write of a local
                           variable, or a required parameter: the index of
                           its slot plus 1 (fx_local_c); 0 for none yet */
      uint32_t symbol;  /* a Symbol of the source: its sp_sym plus 1; 0 for not known yet */
      uint8_t mw;       /* a node of a multiple assignment or of a nested target
                           (fx_mw_split) */
      uint8_t ivar_op;  /* the operator of an op-write of @x (fx_op_of) */
      uint8_t index_op; /* the operator of x[i] op= v (fx_op_of) */
      struct {
        uint8_t block;  /* a block or a lambda: 1 for one that fx_yield_plain takes,
                           3 for one that it takes with one Array, |(a, b)|,
                           2 for any other; 0 for not known yet */
        uint8_t re_touch;   /* (fx_re_block_touches) 0 not known yet, 1 no, 2 when a quiet method has gone loud, 3 yes */
        uint8_t want;   /* the count of the parameters, once block is 1 */
        uint8_t first;  /* 0: their slots are the first ones; 1: the slot of `it` */
      };
    };
  };
  struct {              /* a loop, or the statements of a method or a block, or its begin when it has a rescue or an ensure */
    uint64_t call_room;
    union {
      struct FxCode *code;   /* the bytecode (bc.c) */
      uint64_t room;
    };
    uint32_t node;
    uint8_t no, runs;   /* no: it has none and gets none */
  } bc;
} FxSide;
_Static_assert(sizeof(FxSide) <= 24, "a record of the side table for each node");

/* Where the node is in its record: 16 bytes for a call, 8 for another kind
   with a field before the node, and none for a kind whose fields all have
   their place in node_id. */
#define FX_SIDE_NODE offsetof(FxSide, node)
_Static_assert(FX_SIDE_NODE == 16 && offsetof(FxCallCache, node) == 16 && offsetof(FxSide, bc.node) == 16 &&
               sizeof(FxSide) == 24 && offsetof(FxSide, local) == 20 && offsetof(FxSide, bc.no) == 20 &&
               offsetof(pm_node_t, type) == 0 && offsetof(pm_node_t, flags) == 2 && offsetof(pm_node_t, node_id) == 4 &&
               offsetof(pm_node_t, location) == 8, "the record of a node lies over the start of the node");

/* Whether a node of the kind can have bytecode (FxSide.bc), as a body or as a loop */
static inline int fx_kind_has_code(enum pm_node_type kind) {
  return kind == PM_STATEMENTS_NODE || kind == PM_BEGIN_NODE || kind == PM_WHILE_NODE || kind == PM_UNTIL_NODE;
}
/* Whether n is the body of a method or a block that can have it */
static inline int fx_is_body(const pm_node_t *n) { return n && (PM_NODE_TYPE_P(n, PM_STATEMENTS_NODE) || PM_NODE_TYPE_P(n, PM_BEGIN_NODE)); }

/* The bytes of the record of a node kind before the node; -1 for a kind that
   has no record. */
static inline int fx_side_room(enum pm_node_type kind) {
  switch (kind) {
    case PM_KEYWORD_HASH_NODE: case PM_FORWARDING_SUPER_NODE: return sizeof(FxKwMap);
    case PM_CALL_NODE: case PM_SUPER_NODE: return 16;
    case PM_INSTANCE_VARIABLE_READ_NODE: case PM_INSTANCE_VARIABLE_WRITE_NODE: case PM_INSTANCE_VARIABLE_TARGET_NODE:
    case PM_INSTANCE_VARIABLE_OR_WRITE_NODE: case PM_INSTANCE_VARIABLE_AND_WRITE_NODE:
    case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
    case PM_REGULAR_EXPRESSION_NODE: case PM_INTERPOLATED_REGULAR_EXPRESSION_NODE:
    case PM_MATCH_LAST_LINE_NODE: case PM_INTERPOLATED_MATCH_LAST_LINE_NODE:
    case PM_STRING_NODE: case PM_STATEMENTS_NODE: case PM_BEGIN_NODE: case PM_WHILE_NODE: case PM_UNTIL_NODE:
    case PM_GLOBAL_VARIABLE_READ_NODE: case PM_GLOBAL_VARIABLE_WRITE_NODE: case PM_PARAMETERS_NODE:
    case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE: return 8;
    case PM_LOCAL_VARIABLE_READ_NODE: case PM_LOCAL_VARIABLE_WRITE_NODE: case PM_REQUIRED_PARAMETER_NODE:
    case PM_SYMBOL_NODE: case PM_MULTI_WRITE_NODE: case PM_MULTI_TARGET_NODE: case PM_INDEX_OPERATOR_WRITE_NODE:
    case PM_BLOCK_NODE: case PM_LAMBDA_NODE: case PM_POST_EXECUTION_NODE: return 0;
    default: return -1;
  }
}

typedef struct {
  const char *path;
  char **args;           /* the arguments after the path, for ARGV */
  int nargs;
  pm_constant_pool_t pool;   /* the constants of every file: a node's
                                constant id indexes this one pool */
  FxSource **sources;      /* the parsed files; sources[0] is the main one */
  int nsources, sources_cap;
  uint32_t node_ids;     /* the last number of a read of a constant (fx_const_seen, walk.c) */
  FxClass **classes;   /* Fluxpinel classes; classes[i] has cls_id FX_CLS_BASE + i */
  int nclasses, classes_cap;
  FxClass **builtins;  /* builtin classes made so far */
  int nbuiltins, builtins_cap;
  FxClass *object;     /* Object: top-level def and constants go here */
  sp_RbVal main;         /* the top-level self; a GC root */
  /* one word for compiled code, which looks at both after a call (jit.c): the state that the code was made for, or
     0 to look again (fx_jit_look), and the pending jump */
  _Alignas(8) unsigned ops;
  FxCtl ctl;
  sp_RbVal ctl_val;      /* the value that the jump carries; a GC root */
  sp_RbVal console;      /* IO.console: the terminal, once opened; a GC root (file.c) */
  sp_RbVal popens;       /* IO.popen: the pid of each open child by its IO, a Hash or nil; a GC root (global.c) */
  const void *ctl_target;   /* FX_CTL_RETURN: a FxFrame; FX_CTL_BREAK_BLOCK: a FxBlock */
  uint64_t serial;       /* the last FxFrame.serial */
  const void *kwhash;    /* the Hash that a call passes as keywords (`m(a: 1)`), so
                            that a Hash literal in the last place stays positional */
  int vcall;             /* the next fx_call_self is a bare name (`foo`), whose
                            miss is a NameError */
  FxFrameStack *main_fs;   /* the stack of the frames of a root fiber */
  const char *bt_keep; /* a raise by name is raised again: its next landing keeps bt_locs. The runtime can take
                          the raise with no landing, so this is the class name, to tell a later raise by */
  sp_RbVal ivar_word;               /* the answer of defined?(@x), once it was asked (fx_ivar_word) */
  sp_RbVal bt_locs;    /* the frames of a raise by name that landed (FxBtFrames), for the
                          exception object that fx_caught_obj makes; nil for none */
  const pm_node_t *bt_node;   /* and the node of its raise, for the mark of a NameError */
  sp_RbVal tp_self;    /* trace.c: the self of the statement that runs, and its fiber */
  const FxFrameStack *tp_fs;
  int tp_again;        /* a caught exception is raised again (fx_reraise): no raise event */
  struct { const void *fiber; FxFrameStack *fs; } *fstacks;   /* by fiber */
  int nfstacks, fstacks_cap;
  FxConst *globals;    /* the global variables that the program assigned;
                            marked by the mark hook */
  int nglobals, globals_cap;
  struct { sp_sym from, to; } *gvar_aliases;   /* alias $from $to: to is the name an
                                                   alias stands for (fx_gvar_canon) */
  int ngvar_aliases, gvar_aliases_cap;
  void **procs;          /* the FxProc of each define_method, also of a method
                            that a later definition replaced, as a call of it
                            can still run; marked by the mark hook */
  int nprocs, procs_cap;
  int nusing;            /* the refinements active in all files: zero means no
                            call looks for one */
  uint64_t *undefs;      /* a bit for each name that an undef entry of a table has (fx_undef_mark):
                            a call of any other name looks for no undef */
  size_t undefs_words;
} Fluxpinel;

static Fluxpinel L;

/* A frozen String of the bytes s, in a handle of its own: the value of a
   call that answers a frozen String in CRuby (defined?, ENV[], the
   subject of a MatchData). The handle is new, so the freeze reaches no
   String that the program holds. NULL is nil. */
static inline sp_RbVal fx_box_str_frozen(const char *s) {
  sp_RbVal v = sp_box_str_fresh(s);
  if (v.tag == SP_TAG_OBJ && v.v.p) sp_String_freeze((sp_String *)v.v.p);
  return v;
}

/* $LOAD_PATH as the program has it, with the state that tells whether it and
   the list of the runtime can differ (global.c). key is own, or an address
   that no value has until the program reads the variable. */
typedef struct { const void *data; sp_int len; int32_t frozen; } FxListShape;
static struct {
  const void *key;
  sp_PolyArray *own;
  sp_PolyArray *from;             /* the entries of the two as they were last brought */
  sp_StrArray *seen;              /* together, own's and the runtime's, */
  FxListShape own_was, raw_was;   /* and the shapes */
  char touched;                   /* the program has used own since */
  char stale;                     /* compiled code has run since */
  char loose;                     /* an Enumerator that can change own was made */
  const FxFrameStack *in;         /* a method that changes own as its block runs */
  const char *in_at;              /* (its thread or fiber, and its C frame), or NULL */
} fx_lp = { .key = &fx_lp };
static SP_COLD SP_NOINLINE void fx_load_path_touch(void);

/* The bytes of a String into an Array of Strings. The Array of the runtime
   takes the handle of a String, so the bytes get their handle first. The
   handle and the room in the Array are allocated here, and a collection
   can run in each: the bytes and then the handle are roots until the
   Array holds them. */
static inline void fx_strs_push(sp_StrArray *a, const char *s) {
  SP_GC_ROOT(a);
  SP_GC_ROOT_STR(s);
  sp_String *h = sp_String_new_shared(s);
  SP_GC_ROOT(h);
  sp_StrArray_push_e(a, h);
}
static inline void fx_strs_insert(sp_StrArray *a, sp_int i, const char *s) {
  SP_GC_ROOT(a);
  SP_GC_ROOT_STR(s);
  sp_String *h = sp_String_new_shared(s);
  SP_GC_ROOT(h);
  sp_StrArray_insert_e(a, i, h);
}

/* fx_tu.c: FX_UNLOCKED keeps the call state of this thread over a wait */
static const void *fx_flagged_kw;   /* walk.c */
static void fx_park_save(FxPark *p) {
  p->flagged_kw = fx_flagged_kw;
  p->kwhash = L.kwhash;
  p->vcall = L.vcall;
}
static void fx_park_restore(const FxPark *p) {
  fx_flagged_kw = p->flagged_kw;
  L.kwhash = p->kwhash;
  L.vcall = p->vcall;
}

/* Sets the values of from up to to to nil, two at a time: each frame does it for all of its slots. */
typedef int64_t FxPair __attribute__((vector_size(16), aligned(8), may_alias));
_Static_assert(sizeof(FxPair) == sizeof(sp_RbVal), "a value is two words");
static inline void fx_fill_nil(sp_RbVal *from, sp_RbVal *to) {
  const sp_RbVal nil = sp_box_nil();
  FxPair v;
  memcpy(&v, &nil, sizeof v);
  for (; to - from >= 2; from += 2) {
    ((FxPair *)from)[0] = v;
    ((FxPair *)from)[1] = v;
  }
  if (from < to) *from = nil;
}

/* The record of the node n. A build with -DFX_SIDE_CHECK stops at a node of a
   kind that has none: its record would be bytes of the node before it. */
static inline FxSide *fx_side(const pm_node_t *n) {
#ifdef FX_SIDE_CHECK
  if (fx_side_room(PM_NODE_TYPE(n)) < 0) {
    fprintf(stderr, "fluxpinel: internal error: no record for a %s\n", pm_node_type_to_str(PM_NODE_TYPE(n)));
    fflush(stdout);
    _exit(2);
  }
#endif
  return (FxSide *)(void *)((char *)(uintptr_t)n - FX_SIDE_NODE);
}
static inline FxKwMap *fx_kw_rec(const pm_node_t *n) {
#ifdef FX_SIDE_CHECK
  (void)fx_side(n);
#endif
  return (FxKwMap *)(void *)((char *)(uintptr_t)n - sizeof(FxKwMap));
}

/* The names that the fast calls answer, as Symbols (fx_ops_init, builtin.c) */
static struct {
  int ready;
  sp_sym add, sub, mul, div, mod, lt, le, gt, ge, eq, ne, eqq, band, bor, bxor, shl, shr, aref, aset, push, size,
    length, bang, nilp, emptyp, first, last, keyp, pushw,
    newm, isap, kindp, equalp, has_keyp, includep, memberp, del, dflt, merge, bytesize, getbyte, setbyte, startp, endp, cmp,
    succ, pred, pos, pow, each, each_wi, map, select, reject, times, evenp, oddp, zerop, to_i, to_f, to_s, neg, pop, shift,
    klass, itself, instof, respondp, send, usend, psend, current, tvget, fetch, matchp, call, yield, blockp, iexec, ieval, bindcall,
    missing;
} fx_ops;
static sp_RbVal fx_eval(FxFrame *f, const pm_node_t *n);
static sp_RbVal fx_send(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv);
static sp_RbVal fx_send_b(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk);
static sp_RbVal fx_send_members(sp_RbVal a, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk);
static FxClass *fx_builtin(const char *name);
static sp_RbVal fx_send_v(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            int check, const sp_RbVal *caller);
static sp_RbVal fx_call_self(FxFrame *f, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk);
static sp_RbVal fx_yield(const FxBlock *b, int argc, sp_RbVal *argv);
static sp_RbVal fx_block_proc(const FxBlock *b);
static __attribute__((noreturn)) void fx_arity_error(int argc, int nreq, int nopt, int rest);
static int fx_iter(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_proc_frozen(sp_RbVal r);
static int fx_proc_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out);
static int fx_range_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_hash_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                          sp_RbVal *out);
static int fx_array_hash(sp_RbVal r, const char *name, int argc, sp_RbVal *out);
static int fx_array_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out);
static int fx_string_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out);
static int fx_builtin_call(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);
static FxClass *fx_class_named(const char *name);
static FxClass *fx_class_named_any(const char *name);
static const char *fx_class_key(const FxClass *c);
static int fx_prelude_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out);   /* prelude.c */
static int fx_prelude_has(sp_RbVal r, const char *name);
static void fx_prelude_gap(const char *name, int argc, sp_RbVal *argv);
static int fx_is_string(sp_RbVal v);
static sp_RbVal fx_re_str(const char *s);
static int fx_is_array(sp_RbVal v);
static int fx_fast_call(sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, sp_RbVal *out);   /* builtin.c */
static int fx_integer_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_symbol_class(const FxClass *k, const char *name, int argc, sp_RbVal *out);
static int fx_fast_eqq(sp_RbVal v, sp_RbVal s, sp_RbVal *out);
static sp_RbVal fx_str_to_i(const char *s, sp_int base);
static SP_INLINE FxFrameStack *fx_fs(void);
static void fx_frames_drop(int nroots, const void *sp);
static const pm_node_t *fx_at(const FxFrameStack *s, int d);
static const FxTrace *fx_tr(const FxFrameStack *s, int d);
static const FxMethod *fx_fs_method(const FxFrameStack *s, int d);
static const FxMethod *fx_frame_bt_method(const FxFrame *f);
static sp_RbVal fx_thread_box(sp_thread *t);   /* fiber.c */
static sp_RbVal fx_fiber_box_current(void);
static int fx_object_fallback_ok(sp_RbVal recv, const char *name);   /* builtin.c */
/* direct.c: the builtin methods that a call runs directly */
static FxMethod *fx_direct_on_object(FxClass *k, sp_sym s, int bare);
static FxMethod *fx_direct_on_value(const FxClass *k, sp_RbVal r, sp_sym s);
static FxMethod *fx_direct_on_class(FxClass *k, sp_RbVal r, sp_sym s, int bare);
static int fx_direct_where(FxClass *k);
static int fx_direct_past(sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_eval_block(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);   /* walk.c */
static void fx_direct_arity(sp_RbVal r, sp_sym s, int argc, int bare);
static int fx_direct_run(const FxMethod *m, FxFrame *f, sp_RbVal r, int argc, sp_RbVal *argv, const FxBlock *blk, int named,
                         sp_RbVal *out);
/* A raise, a throw or a jump landed in the C frame at: the method of fx_lp.in
   is over where its own frame was below that one */
static inline void fx_load_path_landed(const void *at) {
  if (SP_UNLIKELY(fx_lp.in != NULL) && fx_lp.in == fx_fs() && fx_lp.in_at < (const char *)at) fx_lp.in = NULL;
}
static FxSource *fx_source_of(const pm_node_t *n);   /* text.c */
static FxSource *fx_source_at(const uint8_t *at);
static int fx_line_at(const uint8_t *at);
static void fx_text_need(const FxSource *s);

/* The node of a def with all its parts. A required file keeps most of its
   defs as source text only (fx_def_drops, load.c), and the first use of one
   parses it. A def that no call uses for some time goes back to its text
   (fx_defs_rest, tree.c). So ask here each time, and keep the node for a
   call of the def only. What asks for the place of a def alone reads
   FxDef.at. */
static const pm_def_node_t *fx_def_parse(FxDef *r);
static inline const pm_def_node_t *fx_def_node(FxDef *r) {
  return __builtin_expect(!(r->tree & FX_DEF_RESTS), 1) ? (const pm_def_node_t *)r->tree : fx_def_parse(r);
}
/* The parameters of a def for a program that asks about the method (Method#parameters) and does not call it. The node that
   this makes goes back to its text again: a program that looks at all its methods would keep the trees of them all. */
static inline const pm_parameters_node_t *fx_def_params(FxDef *r) {
  if (r->tree == FX_DEF_RESTS) r->again = 0;
  return fx_def_node(r)->parameters;
}
static int fx_params_arity(const pm_parameters_node_t *ps, int lambda);
static inline int fx_def_arity(FxDef *r) { return r->arity != FX_DEF_ASK ? r->arity : fx_params_arity(fx_def_params(r), 1); }
/* The def whose node C code reads while it makes objects, with no call of the def around it: it stays (fx_defs_rest) */
static FxDef *fx_def_in_use;
/* Set while a body is made into bytecode, and while machine code is made: the trees of all defs stay. The compilers read
   defs that no frame runs yet, and the String keys of a Hash literal are objects. */
static int fx_bc_busy, fx_jit_busy;
/* The record of a def node: the copy of a tree has its address in equal_loc,
   which the walker does not read (fx_tree_copy, tree.c) */
static inline FxDef *fx_def_of(const pm_def_node_t *d) { return (FxDef *)(uintptr_t)d->equal_loc.start; }
/* A block or lambda node that a Proc has: it can run after the call that it was written for (fx_ran_drop) */
#define FX_BLOCK_KEPT ((pm_node_flags_t)0x2000)
/* A block or lambda node with the ruby2_keywords flag, for each Proc of it and each method of define_method. (An
   eval whose text has a block that can take the flag is parsed at each run: fx_eval_keeps_state.) */
#define FX_BLOCK_R2K ((pm_node_flags_t)0x1000)
/* The names of the locals of a frame are a list in the node of its code. A
   frame on the heap holds it for longer than the code runs (fx_frame_heap),
   so the node has to stay. The capacity of the list tells it: a list in the
   copy of a tree has the capacity that it needs. */
static inline void fx_names_hold(const pm_constant_id_list_t *l) {
  if (l->capacity == l->size) ((pm_constant_id_list_t *)l)->capacity = l->size + 1;
}
static inline int fx_names_held(const pm_constant_id_list_t *l) { return l->capacity != l->size; }
static int fx_library_class(const FxClass *k);        /* load.c */
static int fx_library_code(const pm_node_t *n);
static int fx_library_def(const FxDef *d);
static int fx_library_source(const FxSource *s);   /* the same of a file */
/* The code at is about to give class k (its class side for singleton) a method of the name, or to take it away:
   NotImplementedError where a compiled class has the method (host.c). fx_mixes_compiled: to put the module m in k. */
enum { FX_OVER_ALL, FX_OVER_BEHIND, FX_OVER_OWN };
static void fx_redefines_compiled(const FxClass *k, int singleton, sp_sym name, const uint8_t *at, int over);
static void fx_mixes_compiled(const FxClass *k, const FxClass *m, const uint8_t *at, int over);
static const uint8_t *fx_const_here(void);   /* object.c */
#ifdef FX_KERNEL
static int fx_host_own_code(const uint8_t *at);   /* host.c */
#endif
static int fx_line(const pm_node_t *n);
static void fx_bt_land(sp_Exception *e, const char *cls);
static void fx_bt_raise(sp_RbVal v);
static void fx_sig_hold(FxFrameStack *s);
static int fx_sig_release(FxFrameStack *s);
static void fx_defer_hold(FxFrameStack *s);
static int fx_defer_release(FxFrameStack *s);
/* A switch to another fiber */
#define FX_SWITCH(call) do { FxFrameStack *_fs = fx_fs(); const int _held = fx_sig_release(_fs); call; if (_held) fx_sig_hold(_fs); } while (0)
#define FX_YIELD(call) do { FxFrameStack *_ys = fx_fs(); const int _deferred = fx_defer_release(_ys); FX_SWITCH(call); if (_deferred) fx_defer_hold(_ys); } while (0)
static sp_RbVal fx_exc_of_class(sp_RbVal klass, int argc, sp_RbVal *argv);
static const char *fx_str_mut(sp_RbVal r, const char *name);   /* string.c */
static void fx_frame_tag(FxFrame *f, int kind, const FxMethod *m, const char *cls, const pm_node_t *body,
                         int singleton, int levels);

/* The exception that a handler caught: its class name, message and object
   (NULL when the runtime raised by name only). */
typedef struct {
  const char *cls, *msg;
  void *obj;
} FxCaught;
/* The exception that landed in the handler of this scope. FX_TRY_LANDED
   reads it from the runtime (fx_caught_slot) and keeps it as _fx_landed. */
static FxCaught fx_caught_slot(void);
#define fx_caught() (_fx_landed)
static sp_Exception *fx_caught_obj(FxCaught *c);
static void fx_run_main_source(const FxSource *s);   /* load.c */

/* The events that an enabled TracePoint asks for (trace.c), as lib/fluxpinel/trace_point.rb numbers them */
enum { FX_TP_LINE = 1, FX_TP_CLASS = 2, FX_TP_END = 4, FX_TP_CALL = 8, FX_TP_RETURN = 16, FX_TP_C_CALL = 32, FX_TP_C_RETURN = 64,
       FX_TP_RAISE = 128, FX_TP_B_CALL = 256, FX_TP_B_RETURN = 512 };
static int fx_tp_on;
/* out of the way of the code that runs without a TracePoint */
#define FX_TP_COLD SP_NOINLINE SP_COLD
static FX_TP_COLD void fx_tp_landed(FxCaught *c, sp_Exception **obj);
static FX_TP_COLD sp_RbVal fx_tp_eval(FxFrame *f, const pm_node_t *scope, const pm_node_t *body, int in, int out);
static FX_TP_COLD sp_RbVal fx_tp_stmts(FxFrame *f, const pm_statements_node_t *s, size_t from);
static __attribute__((noreturn)) void fx_reraise(FxCaught c);

/* Pushes a rescue handler and pops it, as the code that spinel emits
   does (src/codegen: begin/rescue). FX_TRY_LANDED restores the GC roots,
   the rescue stack and the walker lock at a landing, and cuts the frame
   stack of Fluxpinel, since a raise skips the cleanup of the frames that
   it unwinds. The two go in one scope. */
#define FX_TRY_PUSH()                                                                \
  int _fx_lockmark = fx_lock_depth();                                                  \
  sp_exc_check_depth();                                                                \
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots;                                          \
  sp_rescue_mark[sp_exc_top] = sp_rescue_sp;                                           \
  sp_exc_msg[sp_exc_top] = 0;                                                          \
  sp_exc_obj[sp_exc_top] = 0;                                                          \
  sp_exc_top++
#define FX_TRY_LANDED(d)                                                             \
  sp_exc_top--;                                                                        \
  /* The landed exception comes first. The runtime keeps it in the slot past  \
     top, which a switch of OS worker clears (sp_exc_ctx_load), and its class \
     in a thread-local that no switch carries; the lock below can park, and   \
     the thread can come back on another worker. The message becomes a copy   \
     of its own, rooted, as the slot owned the one it held (sp_msg_heapify   \
     and the root, as sp_exc_new does), and the object is rooted, as the slot \
     kept it alive. */                                                         \
  FxCaught _fx_landed = fx_caught_slot();                                            \
  sp_gc_nroots = sp_exc_rootmark[sp_exc_top];                                          \
  sp_rescue_sp = sp_rescue_mark[sp_exc_top];                                           \
  sp_Exception *_fx_landed_obj = (sp_Exception *)_fx_landed.obj;                      \
  SP_GC_ROOT(_fx_landed_obj);                                                          \
  const char *_fx_landed_msg = _fx_landed.msg && !sp_exc_msg_sentinel(_fx_landed.msg) \
                                 ? sp_msg_heapify(_fx_landed.msg) : _fx_landed.msg;    \
  SP_GC_ROOT_STR(_fx_landed_msg);                                                      \
  _fx_landed.msg = _fx_landed_msg;                                                     \
  fx_lock_set_depth(_fx_lockmark);   /* after the roots: a lock can park and collect */ \
  fx_bt_land(_fx_landed_obj, _fx_landed.cls);   /* the trace of the frames, before the cut */ \
  if (SP_UNLIKELY(fx_tp_on)) fx_tp_landed(&_fx_landed, &_fx_landed_obj);             \
  fx_fs()->depth = (d);                                                              \
  fx_load_path_landed(__builtin_frame_address(0));                                   \
  L.kwhash = NULL

/* An entry into the walker from the runtime or the kernel: stmt runs
   under the walker lock, which a raise gives up on its way out. So does a
   throw or a jump of the runtime, which goes on to its target. */
#define FX_LOCKED(stmt)                                                                \
  do {                                                                                 \
    fx_lock();                                                                         \
    const int _fx_depth = fx_fs()->depth;                                              \
    FX_TRY_PUSH();                                                                     \
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {                                   \
      stmt;                                                                            \
      sp_exc_top--;                                                                    \
      fx_unlock();                                                                     \
    } else {                                                                           \
      FX_TRY_LANDED(_fx_depth);                                                        \
      if (sp_unwind_kind != SP_UNWIND_NONE) {                                          \
        fx_unlock();                                                                   \
        sp_unwind_resume();                                                            \
      }                                                                                \
      FxCaught _fx_c = fx_caught();                                                    \
      fx_unlock();                                                                     \
      fx_reraise(_fx_c);                                                               \
    }                                                                                  \
  } while (0)

/* A hook of the runtime: as FX_LOCKED from another thread, and a plain
   call from walker code, which holds the lock already. The builtin method
   that converts an argument (to_path, to_str) reads its keywords after it. */
#define FX_HOOKED(stmt)                                                                \
  do {                                                                                 \
    if (fx_lock_depth()) {                                                             \
      const void *_fx_kw = L.kwhash;                                                   \
      stmt;                                                                            \
      L.kwhash = _fx_kw;                                                               \
    } else FX_LOCKED(stmt);                                                            \
  } while (0)
/* time.c: whether v responds to name, private methods too */
static int fx_responds(sp_RbVal v, const char *name);
/* object.c: the operator that the script gives a class of the kernel */
static sp_RbVal fx_script_binop_u(const char *op, sp_RbVal a, sp_RbVal b, sp_bool *handled);
/* iter.c: Method values */
static int fx_method_value_new(sp_RbVal r, sp_RbVal name, int public_only, sp_RbVal *out);
static sp_RbVal fx_method_value_make(sp_RbVal recv, const FxMethod *m, sp_sym name, const FxClass *k, int unbound);
static int fx_is_method_value(sp_RbVal v);
static const FxBlock *fx_method_value_block(sp_RbVal v);
static sp_RbVal fx_method_value_step(void *ctx, int argc, sp_RbVal *argv);
static sp_RbVal fx_method_value_params(const FxMethodValue *mv);
static sp_RbVal fx_proc_params(const FxBlock *b, int as_lambda);
static int fx_method_value_arity(const FxMethodValue *mv);
static int fx_method_value_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                                  sp_RbVal *out);

/* exc.c */
static int fx_is_exc(sp_RbVal v);
static sp_RbVal fx_exc_box(sp_Exception *e);
static int fx_fd_of(sp_RbVal v);                                                   /* process.c */
static int fx_child_fd(sp_RbVal v, int *fd);
static void fx_child_check(sp_RbVal opts);
static void fx_spawn_opts_check(sp_RbVal opts);
static int fx_spawn_has_fds(sp_RbVal opts);
static sp_RbVal fx_past_std(sp_RbVal opts);
static void fx_exec_opts_check(sp_RbVal opts, const char *call);
static sp_RbVal fx_spawn_slot(sp_RbVal opts, sp_PolyArray *slots, int slot, int *owned, int *done);
static void fx_mark_note(sp_Exception *e, const pm_node_t *n);
static int fx_is_exc_class(const FxClass *k);
static sp_RbVal fx_exc_new(FxClass *k, int argc, sp_RbVal *argv, const FxBlock *blk);
static void fx_exc_init(sp_RbVal v, int argc, sp_RbVal *argv);
static int fx_exc_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_exc_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_exc_matches(const char *cls, sp_RbVal ev, sp_RbVal target);
static sp_RbVal fx_re_affix(sp_RbVal r, int start, int argc, sp_RbVal *argv);

/* re.c */
static sp_RbVal fx_re_literal(FxFrame *f, const pm_node_t *n);
static sp_RbVal fx_re_graphemes(const char *s);
static sp_RbVal fx_re_last(void);
static void fx_re_set_last(sp_RbVal v);
static sp_RbVal fx_time_exact(sp_RbVal v);
static const char *fx_gvar_canon(const char *name);
static unsigned fx_gvar_alias_gen;
static FxConst *fx_gvar_slot(sp_sym s);
static FxConst *fx_gvar_kept(const pm_node_t *n, sp_sym s);
static sp_RbVal fx_re_nth(int n);
static sp_RbVal fx_re_backref(const char *g);
static sp_RbVal fx_re_match_write(FxFrame *f, const pm_match_write_node_t *w);
static int fx_re_frame_enter(const FxMethod *m, sp_re_frame *rf);
static int fx_re_is_subst(const char *name);
static int fx_re_subst_objs(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_re_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out);

/* struct.c */
static const FxClass *fx_record_of(const FxClass *k);
static const FxClass *fx_record_class(sp_RbVal r);
static int fx_record_kind(const FxClass *rk);
static void fx_check_super(const FxClass *super);
static void fx_record_init(sp_RbVal self, int argc, sp_RbVal *argv);
static const char *fx_record_inspect(sp_RbVal self);
static int fx_struct_class(FxFrame *f, FxClass *k, const char *name, int argc, sp_RbVal *argv,
                             const FxBlock *blk, sp_RbVal *out);
static int fx_record_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out);
static int fx_record_enum(const char *name);
static int fx_is_env(sp_RbVal r);
static sp_RbVal fx_env_hash(void);
static int fx_data_enum_to_h(sp_RbVal r, const char *name);
static int fx_record_own(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_record_first(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_record_responds(sp_RbVal r, const char *name);

/* fiber.c */
static int fx_fiber_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out);
static int fx_fiber_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static double fx_time_interval(sp_RbVal v, int inf_ok);
static sp_RbVal fx_to_enum(sp_RbVal recv, int argc, sp_RbVal *argv);
static void fx_recv_size_attach(sp_Enumerator *e);
static int fx_toenum_skips_each(sp_RbVal r);
static sp_RbVal fx_to_enum_memo(sp_RbVal recv, const char *m, sp_RbVal memo, int sized);
static int fx_toenum_chain(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_blockless_name(const char *name);
static void fx_exc_from_object(int argc, sp_RbVal *argv);   /* exc.c */
static int fx_enum_over(sp_RbVal r, const char *name, sp_RbVal *out);   /* iter.c */
static void fx_recv_size_attach(sp_Enumerator *e);
static int fx_toenum_with_object(sp_RbVal r, sp_RbVal memo, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_to_enum_b(sp_RbVal recv, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_slice_enum(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_is_slice_enum(sp_RbVal r);
static int fx_slice_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out);
static int fx_reenum_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_slice_step(void *ctx, int argc, sp_RbVal *argv);
static sp_RbVal fx_slice_collect_step(void *ctx, int argc, sp_RbVal *argv);
static int fx_toenum_size(sp_RbVal r, sp_RbVal *out);
static void fx_regroup_size_attach(sp_Enumerator *res, sp_Enumerator *src, sp_int n, int cons);
static int fx_toenum_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_with_index_step(void *ctx, int argc, sp_RbVal *argv);
static int fx_toenum_with_index(sp_RbVal r, sp_int from, const FxBlock *blk, sp_RbVal *out);
static void fx_sched_end(void);
static void fx_thread_set_waiter(sp_RbVal thr, sp_int pid);
#ifdef FX_FAST_VERIFY
static const char *fx_fast_verifying;   /* the name of the call that the chain answers right now (kept.c) */
#endif
static int fx_is_waiter_thread(sp_RbVal r);
static sp_RbVal fx_thread_spawn(const FxBlock *blk);
static sp_RbVal fx_fork(const FxBlock *blk);   /* process.c: Kernel#fork and Process.fork */

/* ffi.c */
static int fx_ffi_class(FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static void fx_ffi_mark(void);
static sp_RbVal fx_ffi_invoke(const struct FxFfi *x, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);
static sp_RbVal fx_native_allocate(FxClass *k);

/* process.c */
static void fx_process_consts(FxClass *c);
static void fx_fcntl_consts(FxClass *c);
static int fx_process_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_process_responds(sp_RbVal r, const char *name);
static int fx_process_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_process_status_core(sp_RbVal r, const char *name, int argc, sp_RbVal *out);

/* file.c */
static sp_RbVal fx_kernel_open(int argc, sp_RbVal *argv, const FxBlock *blk);
static const char *fx_path_arg(sp_RbVal v);
static int fx_file_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_file_responds(sp_RbVal r, const char *name);
static int fx_dir_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);

/* socket.c */
static int fx_sock_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_sock_core(sp_File *f, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_addrinfo_core(sp_RbVal r, const char *name, int argc, sp_RbVal *out);
static void fx_sock_init(void);

/* builtin.c */
static sp_RbVal fx_dig_rest(sp_RbVal v, int argc, sp_RbVal *argv);

/* load.c: a source run under a frame, with the self and the cref of ctx */
static sp_RbVal fx_eval_in(FxFrame *under, const FxFrame *ctx, const char *src, const char *path, int line,
                           FxFrame **kept);

/* iter.c: the blocks of C of a curried Proc and of a composed one */
static sp_RbVal fx_yield_under(const FxBlock *b, sp_RbVal self, FxClass *k, int argc, sp_RbVal *argv);
static sp_RbVal fx_curry_step(void *ctx, int argc, sp_RbVal *argv);
static sp_RbVal fx_compose_step(void *ctx, int argc, sp_RbVal *argv);
static sp_RbVal fx_hash_proc_step(void *ctx, int argc, sp_RbVal *argv);
static sp_PolyPolyHash *fx_hash_mut(sp_RbVal r, const char *name);

/* random.c */
static int fx_random_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_random_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static sp_RbVal fx_respond_to(sp_RbVal r, sp_RbVal a, sp_RbVal all);
static int fx_responds_to_conv(sp_RbVal v, const char *name);
static const char *fx_default_to_s(int cls_id, void *p);
static sp_RbVal fx_try_convert_by(sp_RbVal v, const char *meth, const char *cls, int (*is)(sp_RbVal));
static sp_RbVal fx_respond_to_as(sp_RbVal r, sp_RbVal a, sp_RbVal all, int hook_past_private);
static int fx_responds_kept(const FxClass *k, int on_class, sp_RbVal r, sp_sym s, int all);
static int fx_responds_own(sp_RbVal r, sp_sym s, int all, int hook_past_private);
static int fx_is_a(sp_RbVal v, const FxClass *k);
static int fx_random_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);

/* ostruct.c */
static int fx_ostruct_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_ostruct_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out);
static int fx_ostruct_member(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_ostruct_responds(sp_RbVal r, const char *name);

/* time.c */
static void fx_time_zones_mark(void);
static int fx_time_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_time_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);

/* complex.c */
static int fx_is_complex(sp_RbVal v);
static sp_RbVal fx_kernel_complex(int argc, sp_RbVal *argv, int raise);
static int fx_complex_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_complex_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_to_c(sp_RbVal r, const char *name, int argc, sp_RbVal *out);

/* encoding.c */
static int fx_encoding_const(FxClass *enc, sp_sym name, sp_RbVal *out);
static sp_RbVal fx_unicode_version = { .tag = SP_TAG_NIL };
static int fx_encoding_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_encoding_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);

/* main.c */
static void fx_start(void);

/* host.c */
static void fx_host_init(void);
static sp_RbVal fx_entry_invoke(int i, int argc, sp_RbVal *argv);
static sp_RbVal fx_extm_invoke(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);
/* cext.c: the C extensions of gems. FX_CEXT 0 is a build with none. */
#ifndef FX_CEXT
#define FX_CEXT 0
#endif
static sp_RbVal fx_cext_invoke(const FxMethod *m, const struct FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxBlock *blk);
static sp_RbVal fx_cext_allocate(FxClass *k);
static int fx_cext_require(const char *name, int is_path);
static int fx_cext_require_built(const char *name);
static void fx_re_gone_mark(void);   /* re.c */
static void fx_cext_mark(void);
static void fx_running_mark(void);   /* load.c */
static sp_RbVal fx_cext_block_step(void *ctx, int argc, sp_RbVal *argv);

/* load.c */
static int fx_load_call(const pm_node_t *n, sp_RbVal self, int on_kernel, const char *name, int argc,
                          sp_RbVal *argv, sp_RbVal *out);
static sp_RbVal fx_require_lib(const char *name);
static sp_RbVal fx_require(const pm_node_t *n, const char *arg, int rel);
static void fx_require_exact(const char *path);

/* RUBY_DESCRIPTION of Fluxpinel, which `fluxpinel -v` prints: the version
   of Fluxpinel, the commit of spinel and the version of Ruby that spinel
   gives (the Makefile). */
#define FX_DESCRIPTION \
  "fluxpinel " FX_VERSION " (spinel " FX_SPINEL_REV ", ruby " FX_RUBY_VERSION ") [" SP_RUBY_ARCH "-" SP_RUBY_OS "]"

/* responds.c */
static int fx_rs_responds(sp_RbVal r, const char *mn);
static int fx_rs_has_row(const char *name);
static int fx_rs_singleton(const char *cls, const char *mn);
static int fx_rs_known(sp_RbVal r, const char *mn);
static int fx_rs_lacks(sp_RbVal r, const char *mn);
static int fx_rs_errno_name(const char *name);
static void fx_rs_errno_names_push(sp_PolyArray *a);
static int fx_rs_own(sp_RbVal r, const char *mn);
static sp_RbVal fx_to_h_pair(sp_RbVal pair, sp_int idx);
static int fx_rs_own_of(const char *cls, const char *mn);
static int fx_rs_own_bound_of(const char *cls, const char *mn);
static sp_bool fx_hash_eql(sp_RbVal a, sp_RbVal b);
static int fx_rs_own_private_of(const char *cls, const char *mn);
static const char *fx_rs_owner(const char *cls, const char *mn);
static const char *fx_rs_sing_owner(const char *cls, const char *mn);
static const char *fx_rs_sing_owner_name(const char *cls, const char *mn);
static int fx_bt_builtin_enter(const char *cls, const char *name, int singleton);
static void fx_bt_builtin_exit(int *d);
static int fx_rs_has_row(const char *name);
static int fx_rs_instance(const char *cls, const char *mn);
static int fx_rs_exc_responds(sp_RbVal r, const char *mn);
static int fx_rs_exc_listed(sp_RbVal r);
static int fx_rs_class_own(const char *cls, const char *mn);
static int fx_rs_private(const char *cls, const char *mn);
static int fx_rs_private_defined(const FxClass *k, const char *mn, int inherit);
static void fx_rs_private_names(sp_PolyArray *a, const char *cls);
static int fx_rs_defined(const FxClass *k, const char *mn, int inherit);
static void fx_rs_own_names(sp_PolyArray *a, const char *cls);
static void fx_rs_singleton_names(sp_PolyArray *a, const char *cls);
static void fx_names_push(sp_PolyArray *a, sp_sym s);   /* object.c */
/* The ancestors of a class, one entry for each: the first one of c, and
   the one after e (object.c). The count of the ancestors has no limit. */
static const FxEntry *fx_anc_first(const FxClass *c);
static const FxEntry *fx_anc_next(const FxEntry *e);
static sp_RbVal fx_global_names(void);   /* global.c */

/* global.c */
static sp_RbVal fx_gvar_eval(FxFrame *f, const pm_node_t *n);
static int fx_gvar_stdout(sp_RbVal *out);
static sp_RbVal fx_gvar_get(const char *name);
/* ARGF (global.c): the stream it reads now (an IO, or nil), the name of
   that file, whether a file was opened yet, and the lines read. The mark
   hook of object.c keeps the two values. */
static struct {
  sp_RbVal file, name;
  int started;
  sp_int lineno;
} fx_argf = { { .tag = SP_TAG_NIL }, { .tag = SP_TAG_NIL }, 0, 0 };
static int fx_argf_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_argf_responds(sp_RbVal r, const char *name);
static int fx_enumerable_listed(const char *name);
static sp_RbVal fx_io_select(int argc, sp_RbVal *argv);
static void fx_gvar_set(const char *name, sp_RbVal v);
static void fx_gvar_alias(sp_sym from, const char *old);
static int fx_is_io(sp_RbVal v);
static int fx_is_stat(sp_RbVal v);
static int fx_io_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_io_console(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_env_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_is_proc(sp_RbVal v);
static int fx_is_rt_proc(sp_RbVal v);
static sp_RbVal fx_proc_in(sp_RbVal v);
static int fx_is_range(sp_RbVal v);
static int fx_is_hash(sp_RbVal v);
static sp_RbVal fx_clone_kwargs(sp_RbVal h);
static sp_RbVal fx_class_copy(sp_RbVal r, FxClass *k, int clone, sp_RbVal fz, sp_RbVal kw);
static int fx_class_copyable(const FxClass *k);
static int fx_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_kernel_drops_block(const char *name);
static int fx_object_no_block(const char *name);
static void fx_trace_missing(const char *owner, const char *name, int argc);
static int fx_builtin_responds(sp_RbVal r, const char *name);
static int fx_is_plain_time(sp_RbVal v);   /* a Time of no subclass of the program */
static int fx_time_eq_cmp(sp_RbVal r, sp_RbVal v, FxMethod *m);
static int fx_enum_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out);
static int fx_enum_helpers_builtin(void);
static int fx_prelude_enum_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                                sp_RbVal *out);
static int fx_enum_core_of(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out, int bound);
static sp_RbVal fx_enum_walk_step(void *ctx, int argc, sp_RbVal *argv);
static void fx_comparable_eq(sp_RbVal r, sp_RbVal arg, sp_RbVal *out);
/* The real path of this binary (fx_exe_path of main.c): RbConfig.ruby. */
static const char *fx_exe_real;
/* The libraries and the build kit. The Makefile names their paths
   (FX_PACKAGES_DIR, FX_BUILTINS_DIR, FX_LIB_DIR, FX_KIT_CONF); a build in
   a spinel checkout also names the checkout, FX_ROOT, and the path of the
   binary in it, FX_ROOT_EXE. A binary that moved with the files of its
   checkout (a copy, or an archive unpacked on another machine) reads the
   files of the tree it is in: each of the four paths is then the path
   under that tree when the file is there, else the path of the Makefile
   (fx_relocated, load.c). */
#if defined(FX_ROOT) && !defined(FX_EMBED)
#define FX_RELOCATABLE 1
static const char *fx_moved_root(void);
static const char *fx_relocated(const char *path);
static const char fx_packages_dir_built[] = FX_PACKAGES_DIR, fx_builtins_dir_built[] = FX_BUILTINS_DIR,
                  fx_lib_dir_built[] = FX_LIB_DIR;
#undef FX_PACKAGES_DIR
#undef FX_BUILTINS_DIR
#undef FX_LIB_DIR
#define FX_PACKAGES_DIR fx_relocated(fx_packages_dir_built)
#define FX_BUILTINS_DIR fx_relocated(fx_builtins_dir_built)
#define FX_LIB_DIR fx_relocated(fx_lib_dir_built)
#ifdef FX_KIT_CONF
static const char fx_kit_conf_built[] = FX_KIT_CONF;
#undef FX_KIT_CONF
#define FX_KIT_CONF fx_relocated(fx_kit_conf_built)
#endif
#endif
/* dir followed by rel ("/thread_group.rb"): a path made once with malloc and
   kept, so nothing the collector owns is held while more are made (a String
   of sp_sprintf, freed by a collection between two comparisons). dir is
   FX_LIB_DIR or another: kept for good (a literal, or fx_relocated's). */
#include <pthread.h>
static const char *fx_dir_path(const char *dir, const char *rel) {
  static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
  static struct { const char *dir, *rel; char *path; } memo[64];
  static int n;
  pthread_mutex_lock(&lock);
  for (int i = 0; i < n; i++)
    if (!strcmp(memo[i].dir, dir) && !strcmp(memo[i].rel, rel)) { char *p = memo[i].path; pthread_mutex_unlock(&lock); return p; }
  size_t len = strlen(dir) + strlen(rel) + 1;
  char *p = malloc(len);
  if (!p) { fprintf(stderr, "fluxpinel: out of memory\n"); exit(1); }
  snprintf(p, len, "%s%s", dir, rel);
  if (n < 64) { memo[n].dir = dir; memo[n].rel = rel; memo[n].path = p; n++; }
  pthread_mutex_unlock(&lock);
  return p;
}
static void fx_autoload_ran(const char *path);
static int fx_autoload_running_here(const FxLoading *p, const char *path);
static int fx_autoload_same(const FxLoading *p, const char *path);
static int fx_autoload_provided(const char *path);
static void fx_feats_mark(void);
static int fx_lib_in(const char *name, const char *const *list);
static int fx_feature_in_path(const char *path);
static int fx_autoload_provided_quiet(const char *path);
/* The features of --enable and --disable (fx_options of main.c), as ruby
   names them: gems is on unless --disable-gems (then RbConfig and Gem are
   not defined before the program, and a require of rbconfig or rubygems
   defines them), and frozen_string_literal is on unless
   --disable=frozen-string-literal: each plain string literal of each file
   is frozen, as in the code that spinel emits. A host build keeps these
   defaults. */
static int fx_gems = 1;
static int fx_did_you_mean = 1;   /* --disable=did_you_mean */
/* The categories of warnings that -w, -W and -W:category set, in the order
   of the names: -1 for one that they leave as it is, 0 off, 1 on
   (fx_options of main.c). Warning takes them when it loads. */
static const char *const fx_warn_names[] = { "deprecated", "experimental", "performance", "strict_unused_block" };
#define FX_WARN_N ((int)(sizeof fx_warn_names / sizeof fx_warn_names[0]))
static int fx_warn_cats[] = { -1, -1, -1, -1 };
static int fx_gem_known(const char *name);
static int fx_gem_activate(const char *name);
static int fx_frozen_literals = 1;
static int fx_other_encodings;   /* a source is in another encoding than UTF-8 */
static __attribute__((noreturn)) void fx_unsupported(const pm_node_t *n, const char *what);
static __attribute__((noreturn)) void fx_gap(const char *what);
static int fx_native_has_row(const FxClass *k);
static FxClass *fx_extend_target(sp_RbVal obj);
static sp_sym fx_sym(pm_constant_id_t id);
static sp_RbVal fx_new_string(const uint8_t *p, size_t len);
static void fx_lit_mark(void);
static int fx_str_interned(sp_RbVal v);
static int fx_singleton_frozen(sp_RbVal v);
static int fx_is_regexp(sp_RbVal v);   /* re.c */
static int fx_exc_is(sp_RbVal v, const char *name);   /* exc.c */

/* object.c */
static FxClass *fx_class_of(sp_RbVal v);
static FxClass *fx_class_value(sp_RbVal v);
static sp_RbVal fx_class_box(const FxClass *c);
static sp_RbVal fx_loop_enum(sp_RbVal recv);   /* walk.c */
static FxMethod *fx_find_method(const FxClass *c, sp_sym name);
static FxMethod *fx_find_hook(sp_RbVal r, const char *hook);
static FxMethod *fx_output_method(sp_RbVal so, const char *name);
static FxMethod *fx_find_smethod(const FxClass *c, sp_sym name);
static int fx_super_has_builtin(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen,
                                  const char *name);
static const FxEntry *fx_super_start(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen);
static FxMethod *fx_find_super(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen,
                                   const FxEntry **found);
static sp_RbVal fx_invoke(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv);
static sp_RbVal fx_invoke_b(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_object_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_class_core(FxFrame *f, sp_RbVal r, const char *name, int argc, sp_RbVal *argv,
                           const FxBlock *blk, sp_RbVal *out);
static SP_INLINE int fx_is_fx_object(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id >= FX_CLS_BASE && v.v.p;
}
static sp_RbVal fx_class_cmp_int(sp_RbVal c);   /* array.c */
static __attribute__((noreturn)) void fx_range_expected(sp_RbVal g);   /* object.c */
static int fx_is_kernel_object(sp_RbVal v);
static int fx_basic_only(sp_RbVal r, const char *name);
static __attribute__((noreturn)) void fx_key_missing(sp_RbVal r, sp_RbVal key);
static sp_int fx_identity_hash(sp_RbVal v);
static int fx_kernel_after(const FxClass *c, const FxMethod *m);
static int fx_unknown_builtin(const char *name);
static int fx_autoload_set(FxClass *c, sp_sym name, const char *path);
/* Set from the first const_added that the program defines or undefines.
   Before that no write has a hook to look for. */
static int fx_const_added_seen;
static int fx_set_backtrace_seen, fx_exception_seen;
static void fx_const_added_call(FxClass *c, sp_sym name, sp_RbVal v);
static FxMethod *fx_const_added_hook(FxClass *c, int *undef);

/* Inline, so a write of a program with no const_added costs one test. */
static inline void fx_const_added(FxClass *c, sp_sym name, sp_RbVal v) {
  if (fx_const_added_seen) fx_const_added_call(c, name, v);
}
static int fx_const_autoload_dead(const FxClass *c, sp_sym name);
static void fx_autoload_builtin(FxClass *c, sp_sym name, const char *path);
/* An instance of a class of the program under Array, Hash or String: its
   Array, Hash or String handle, with the class and its ivars after it
   (object.c). */
typedef struct {
  sp_int inst_id;
  sp_RbVal ivars;   /* the hidden object of the ivars, or nil */
} FxSubTail;
typedef struct FxArraySub {
  sp_PolyArray a;
  FxSubTail t;
} FxArraySub;
typedef struct FxHashSub {
  sp_PolyPolyHash h;
  FxSubTail t;
} FxHashSub;
typedef struct FxStrSub {
  sp_String s;
  FxSubTail t;
} FxStrSub;
typedef struct FxTimeSub {
  sp_Time tm;
  FxSubTail t;
  unsigned char inited;
} FxTimeSub;
static FxSubTail *fx_bsub_tail_find(sp_RbVal v);
static sp_RbVal fx_bsub_unview_of(sp_RbVal v);
static void fx_arysub_scan(void *p);
static void fx_hashsub_scan(void *p);
static void fx_strsub_scan(void *p);
static void fx_timesub_scan(void *p);
static SP_INLINE int fx_bsub_scan(const void *p) {
  const sp_gc_hdr *h = (const sp_gc_hdr *)p - 1;
  return h->scan == fx_arysub_scan || h->scan == fx_strsub_scan || h->scan == fx_hashsub_scan || h->scan == fx_timesub_scan;
}
/* The class and the ivars of an instance of a subclass of Array, Hash,
   String or Time, or NULL for any other value. */
static SP_INLINE FxSubTail *fx_bsub_tail(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || (v.cls_id != SP_BUILTIN_STRBUF && v.cls_id != SP_BUILTIN_POLY_ARRAY &&
      v.cls_id != SP_BUILTIN_POLY_POLY_HASH && v.cls_id != SP_BUILTIN_TIME) || SP_LIKELY(!fx_bsub_scan(v.v.p))) return NULL;
  return fx_bsub_tail_find(v);
}
/* The runtime hands a hook an instance of a class under Array, Hash, String
   or Time boxed under its class (sp_poly_bsub_obj); the value of the program
   is the box of its handle. Any other value comes back as it was. */
static SP_INLINE sp_RbVal fx_bsub_unview(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id < FX_CLS_BASE || !v.v.p || SP_LIKELY(!fx_bsub_scan(v.v.p))) return v;
  return fx_bsub_unview_of(v);
}
/* Whether v, boxed as an Array, a Hash or a String, is an instance of a
   subclass of the program or of a kernel: a fast path has no answer for it. */
#define fx_of_subclass(v) (fx_bsub_tail(v) || fx_kernel_bsub(v) >= 0)
static FxArraySub *fx_arysub_of(sp_RbVal v);
static FxHashSub *fx_hashsub_of(sp_RbVal v);
static FxStrSub *fx_strsub_of(sp_RbVal v);
static FxTimeSub *fx_timesub_of(sp_RbVal v);
static int fx_is_time_class(const FxClass *k);
static int fx_bsub_cls_id(const FxClass *k);
static sp_RbVal fx_timesub_wrap(FxClass *k, const sp_Time *src);
static void fx_timesub_check(sp_RbVal v);
static void fx_timesub_copy_init(sp_RbVal dst_v, sp_RbVal src_v);
static void fx_strsub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk);
static void fx_timesub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_is_bsub_class(const FxClass *k);
static int fx_class_unmade(FxClass *k, sp_sym name);
static FxMethod *fx_class_reopened(FxClass *k, sp_sym sym, const char *name);
static int fx_new_ready(FxClass *k, int argc);
static sp_RbVal fx_new_alloc(FxClass *k);
static int fx_eqq_ready(FxClass *k);
static sp_RbVal fx_bsub_copy(sp_RbVal v, int clone);
static sp_RbVal fx_bsub_copy_kw(sp_RbVal v, int clone, sp_RbVal kw);
static void fx_arysub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk);
static void fx_hashsub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk);
static void fx_hashsub_fill(sp_RbVal to, sp_RbVal from);
static sp_RbVal fx_bsub_new(FxClass *k);
static sp_RbVal fx_bsub_like(sp_RbVal v);
/* Whether a value with this class id, or one that shares its bit, was given a singleton class: most classes
   have no such object, and this spares their values the search of fx_weak. */
static uint64_t fx_singleton_ids[64];
static inline uint64_t *fx_singleton_word(sp_int id) { return &fx_singleton_ids[(unsigned)id >> 6 & 63]; }
static inline uint64_t fx_singleton_bit(sp_int id) { return (uint64_t)1 << ((unsigned)id & 63); }
static FxClass *fx_singleton_find(sp_RbVal v, int create);
static SP_INLINE FxClass *fx_singleton_of(sp_RbVal v, int create) {
  if (v.tag != SP_TAG_OBJ || !v.v.p) return NULL;
  if (!create && SP_LIKELY(!(*fx_singleton_word(v.cls_id) & fx_singleton_bit(v.cls_id)))) return NULL;
  return fx_singleton_find(v, create);
}
static void fx_singleton_copy(sp_RbVal src, sp_RbVal dst);
static int fx_undef_hit(const FxClass *k, sp_sym name);
static void fx_set_subclass_compat(FxClass *c);
static int fx_location_class(const FxClass *k, const char *name, sp_RbVal *out);
static void fx_include_module(FxClass *k, FxClass *m);
static FxClass *fx_wrap_of(sp_RbVal self);
static int fx_main_like(sp_RbVal self);
static int fx_is_kernel(sp_RbVal v);
static FxClass *fx_meta_scope(FxClass *k, FxClass *around);
static int fx_kw_exception(sp_RbVal kw);
static FxClass *fx_lookup_class(sp_RbVal v);
static int fx_singleton_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                               sp_RbVal *out);
/* Binding (binding.c) */
static void fx_binding_init(void);
static int fx_is_binding(sp_RbVal v);
static sp_RbVal fx_binding_new(FxFrame *f, struct sp_re_home_box *re_home, const char *path, int line);
static sp_RbVal fx_binding_eval(sp_RbVal bv, const char *src, const char *path, int line);
static int fx_binding_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);
static int fx_binding_responds(const char *name);
/* Thread::Backtrace::Location (location.c) */
static void fx_location_init(void);
static int fx_is_location(sp_RbVal v);
static sp_RbVal fx_locations_build(const FxFrameStack *s, int top, int skip, sp_int len);
static sp_RbVal fx_bt_frames(const FxFrameStack *s, int top);
static sp_StrArray *fx_exc_backtrace(sp_Exception *e);
static sp_RbVal fx_bt_locations(sp_Exception *e);
static int fx_each_caller_location(int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_location_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out);
static int fx_location_responds(const char *name);
static sp_RbVal fx_trap(int argc, sp_RbVal *argv, const FxBlock *blk);   /* walk.c */
static int fx_range_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);   /* walk.c */
static const char *fx_eval_source_name(const FxFrame *f);   /* walk.c */
static const char *fx_eval_source_name_top(void);
static int fx_kernel_block(FxFrame *f, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_for_step(void *ctx, int argc, sp_RbVal *argv);   /* walk.c */
static sp_RbVal fx_eval_string(FxFrame *f, sp_RbVal self, int argc, sp_RbVal *argv);   /* load.c */
/* refinements (walk.c) */
static int fx_refine(FxFrame *f, FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                     sp_RbVal *out);
static FxClass *fx_class_anon(int is_module, FxClass *super, FxClass *lexical);   /* struct.c */
static const FxMethod *fx_frame_method(const FxFrame *f);
/* the plain part of YAML (yaml.c) */
static sp_RbVal fx_yaml_plain_load(sp_RbVal *argv);

/* Marshal (marshal.c) */
static void fx_marshal_init(void);
static int fx_marshal_fn(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_marshal_responds(const char *name);
/* The role of a source at its run (load.c). A source of the API
   (Fluxpinel.eval, host.c) has the frame of a main program, but it is not
   the main program: it can run before that one. */
enum { FX_RUN_REQUIRED, FX_RUN_MAIN, FX_RUN_API };
static sp_RbVal fx_run_source_as(const FxSource *s, int main);

/* fiber.c */
static int fx_queue_kind(FxClass *k);
static sp_RbVal fx_native_held(sp_RbVal v);
static void fx_native_copy(sp_RbVal cp);
static void fx_native_freeze(sp_RbVal v);
static int fx_is_ostruct(sp_RbVal v);
static void fx_queue_init(sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_native_own(const char *name);
static int fx_native_hit(int kind, const char *name);
static sp_RbVal fx_queue_inner(sp_RbVal self);
static int fx_queue_delegate(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);

/* hash.c */
static inline sp_RbVal fx_hash_at(sp_PolyPolyHash *h, sp_RbVal k);
static int fx_v_changed(sp_RbVal v, sp_sym s);   /* kept.c */
static inline int fx_hash_try(sp_PolyPolyHash *h, sp_RbVal k, sp_RbVal *out);
static inline int fx_hash_has(sp_PolyPolyHash *h, sp_RbVal k);
static inline int fx_hash_plain_key(sp_RbVal k);
static sp_RbVal fx_hash_box(sp_PolyPolyHash *h);
static sp_PolyPolyHash *fx_hash_dup(sp_PolyPolyHash *h);
static void fx_block_parts(const pm_node_t *n, const pm_constant_id_list_t **locals, const pm_node_t **params,
                           const pm_node_t **body);
static int fx_r2k_flagged(sp_RbVal v);
static sp_RbVal fx_r2k_flag_copy(sp_PolyPolyHash *h);
static sp_RbVal fx_r2k_flag(sp_RbVal v);
/* whether a Hash was flagged or a method ruby2_keywords, so a call checks for the flag */
static int fx_r2k_used;

/* array.c */
static FxMethod *fx_hook_method(sp_RbVal v, const char *name);

static int fx_proc_arity(const FxBlock *b);

/* What a name in the text of a function stands for is looked up once: the Symbol, the builtin class (one that is
   there stays), and the text of the Symbol for a call by name (fx_name_sym knows that address). */
#if defined(__GNUC__) || defined(__clang__)
#define FX_ONCE(s, type, none, get) __builtin_choose_expr(__builtin_constant_p(s), ({ \
  static type y_ = none; if (SP_UNLIKELY(y_ == none)) y_ = get; y_; }), get)
#define sp_sym_intern(s) FX_ONCE(s, sp_sym, -1, (sp_sym_intern)(s))
#define fx_builtin(s) FX_ONCE(s, FxClass *, NULL, (fx_builtin)(s))
#define FX_NAME(s) __builtin_choose_expr(__builtin_constant_p(s), FX_ONCE(s, const char *, NULL, sp_sym_to_s((sp_sym_intern)(s))), s)
#define fx_send(v, name, ...) (fx_send)(v, FX_NAME(name), __VA_ARGS__)
#define fx_send_b(v, name, ...) (fx_send_b)(v, FX_NAME(name), __VA_ARGS__)
#endif
#endif
