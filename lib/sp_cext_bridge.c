/* Opted-in compiler bridge. The retained recorder objects are linked again;
 * deterministic Init registrations bind the same zero-based function slots. */
#ifdef SP_CEXT
#include "sp_cext.h"
#include "sp_string.h"
#include "sp_enc.h"
#include "sp_hash.h"
#include <ruby/encoding.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>
#include <math.h>
#include "sp_setjmp.h"
#include "sp_exc_ctx.h"
#include "sp_enum.h"
void sp_exc_arm(jmp_buf);
void sp_exc_disarm(void);
const char *sp_exc_cur_cls(void);
const char *sp_exc_cur_msg(void);
void *sp_exc_cur_obj(void);
void sp_fiber_reraise(const char *, const char *, void *);
sp_RbVal sp_raise_nomethod(const char *);
const char *sp_nomethod_msg_args(const char *, sp_RbVal, sp_int, sp_RbVal *);
/* The nonlocal exit that reached a C frame's sp_exc_arm: taken before the
 * frame is disarmed, and passed on once the frame has put its state back. A
 * throw or break unwinding through C resumes; a raise is raised again. */
typedef struct { int unwind; const char *cls, *msg; void *obj; } CextExit;
static CextExit cext_exit_take(void) {
    CextExit e;
    e.unwind = sp_cext_unwinding();
    e.cls = sp_exc_cur_cls(); e.msg = sp_exc_cur_msg();
    e.obj = sp_exc_cur_obj();
    return e;
}
static void cext_exit_resume(CextExit e) __attribute__((noreturn));
static void cext_exit_resume(CextExit e) {
    if (e.unwind) sp_cext_resume_unwind();
    else sp_fiber_reraise(e.cls, e.msg, e.obj);
    abort();
}
extern void (*sp_user_init_copy_hook_lib)(sp_RbVal, sp_RbVal, int);
extern int (*sp_poly_is_a_hook_lib)(sp_RbVal, sp_Class);
VALUE rb_mKernel;
VALUE rb_cObject, rb_cBasicObject, rb_cClass, rb_cModule;
VALUE rb_cString, rb_cArray, rb_cHash, rb_cInteger, rb_cFloat, rb_cIO;
VALUE rb_cSymbol, rb_cNumeric;
#define CLASS(variable,name,module) VALUE variable;
SP_CEXT_CLASSES(CLASS)
#undef CLASS
sp_RbVal (*sp_cext_class_lookup_fn)(const char *);
void *(*sp_cext_object_alloc_fn)(int);
void *(*sp_cext_class_alloc_fn)(int);
static sp_cext_extension *binding;
static size_t next_function, next_constant, next_anonymous;
/* Volatile journal fields survive longjmp; each nested Init owns only its
 * newly registered constant addresses, not the process-wide root registry. */
typedef struct { VALUE **addresses; size_t count; } InitRoots;
static volatile InitRoots *init_roots;
#define current_block sp_cext_block()

/* The VALUE of what Ruby answered to C: sp_cext_value, with its usual cases in line. */
static inline VALUE answer(sp_RbVal v) {
#ifdef SP_CEXT_DIRECT
    if (v.tag == SP_TAG_INT) {
        if (SP_LIKELY(v.v.i >= RUBY_FIXNUM_MIN && v.v.i <= RUBY_FIXNUM_MAX)) return LONG2FIX(v.v.i);
    } else if (v.tag == SP_TAG_OBJ) {
        sp_cext_arena_blk *a = sp_cext_arena_cur;
        if (SP_LIKELY(sp_cext_direct_obj_p(v)) && SP_LIKELY(a->n < a->cap) && sp_cext_arena_depth &&
            SP_LIKELY((*sp_cext_stamp_word(v.v.p) & SP_CEXT_STAMP_MASK) == sp_cext_stamp_of(SP_CEXT_STAMP_OBJ, v.cls_id)))
            return a->entries[a->n++] = (VALUE)(uintptr_t)v.v.p;
    } else if (v.tag == SP_TAG_NIL) return Qnil;
    else if (v.tag == SP_TAG_FLT) {
        VALUE f;
        if (SP_LIKELY(sp_cext_flonum_of((double)v.v.f, &f))) return f;
    }
#endif
    return sp_cext_value(v);
}

/* Ruby may yield or raise while the extension lock is suspended. Restore the
 * complete recursive depth before propagating either kind of nonlocal exit. */
static sp_RbVal call_ruby_unlocked(int kind, const char *key, sp_RbVal receiver,
                                 int argc, const sp_RbVal *args, sp_Proc *block,
                                 sp_int *raw) {
#ifndef SP_THREADS
    /* No lock to take back: whatever leaves Ruby goes straight to the landing that catches it, over the C frames in
     * between, as a raise of theirs does, and the landing puts the state of the call back (sp_cext_arena_back). */
    if (!sp_cext_live) {
        sp_cext_views_sync();
        if (!raw) return sp_cext_dispatch_fn(kind, key, receiver, argc, args, block);
        _sp_proc_poly_ret = sp_box_nil();
        sp_proc_call(block, argc, raw);
        return _sp_proc_poly_ret;
    }
#endif
    unsigned depth = sp_cext_lock_suspend();   /* (stores what C wrote through RARRAY_PTR) */
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); sp_gc_nroots = roots;
        sp_cext_lock_resume(depth);
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    sp_RbVal result;
    if (raw) {
        _sp_proc_poly_ret = sp_box_nil();
        sp_proc_call(block, argc, raw);
        result = _sp_proc_poly_ret;
    } else {
        result = sp_cext_dispatch_fn(kind, key, receiver, argc, args, block);
    }
    SP_GC_ROOT_RBVAL(result);
    sp_exc_disarm(); sp_cext_lock_resume(depth);
    return result;
}
/* The same for a function of the runtime that waits or runs a trap. */
void sp_cext_unlocked(void (*function)(void *), void *data) {
#ifdef SP_THREADS
    unsigned depth = sp_cext_lock_suspend();
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); sp_gc_nroots = roots;
        sp_cext_lock_resume(depth);
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    function(data);
    sp_exc_disarm(); sp_cext_lock_resume(depth);
#else
    sp_cext_views_sync();   /* (a trap may run) */
    function(data);
#endif
}

static const char *class_name(VALUE v) {
    sp_RbVal r = sp_cext_rbval(v);
    if (r.tag != SP_TAG_CLASS) sp_raise_cls("TypeError", "class or module expected");
    if (r.cls_id == SP_CLASS_BY_NAME) return r.v.s;
    if (sp_obj_cls_name_fn) return sp_obj_cls_name_fn((int)r.v.i);
    sp_raise_cls("TypeError", "unknown C extension class");
}
#ifdef SP_CEXT_DIRECT
/* What an extension object's inline accessors ask the bridge to have found
 * out (include/ruby/spinel_direct.h). Both are written under the extension
 * lock, which every C frame that reads them holds. Both hold only answers
 * the class id alone gives for the whole run, which is so of the ids a
 * compiled program fixes: a class id says whether its objects start with
 * sp_cext_data, and an immediate's class never changes. An answer that comes
 * from somewhere else (a host that numbers its classes while it runs, or
 * decides object by object which of them carry data) must not be recorded. */
VALUE sp_cext_immediate_class[SP_CEXT_IMMEDIATE_KINDS];
uint32_t sp_cext_data_classes[SP_CEXT_DATA_CLASS_SLOTS];
/* The class of a Fixnum, a flonum or a Symbol is one value for the whole
 * run. It is remembered once it is a VALUE that stays what it is: a class by
 * its id, which is an immediate, or the handle one of the builtin constants
 * below keeps registered. */
static void immediate_class_found(VALUE object, VALUE klass) {
    int kind;
    VALUE builtin;
    if (FIXNUM_P(object)) { kind = SP_CEXT_IMMEDIATE_FIXNUM; builtin = rb_cInteger; }
    else if (FLONUM_P(object)) { kind = SP_CEXT_IMMEDIATE_FLONUM; builtin = rb_cFloat; }
    else if (SYMBOL_P(object)) { kind = SP_CEXT_IMMEDIATE_SYMBOL; builtin = rb_cSymbol; }
    else return;
    if (sp_cext_immediate_class[kind] != Qfalse) return;
    if ((klass & 0xff) == SP_CEXT_CLASS_FLAG || (klass == builtin && klass != Qfalse)) sp_cext_immediate_class[kind] = klass;
}
#else
#define immediate_class_found(object, klass) ((void)0)
#endif
VALUE rb_obj_class(VALUE object) {
    if(sp_cext_live)return sp_cext_value(sp_cext_live->class_of(sp_cext_rbval(object)));
    VALUE klass = sp_cext_value(sp_cext_object_class(sp_cext_rbval(object)));
    immediate_class_found(object, klass);
    return klass;
}
/* CLASS_OF: a class or module has a singleton class (the id beside its own, sp_sclass_id) */
VALUE sp_cext_class_of(VALUE object) {
    if(!sp_cext_live) {
        sp_RbVal value=sp_cext_rbval(object);
        if(value.tag==SP_TAG_CLASS && value.cls_id!=SP_CLASS_BY_NAME && !sp_sclass_id_p(value.v.i))
            return sp_cext_value(sp_box_class((sp_Class){sp_sclass_id(value.v.i),NULL}));
    }
    return rb_obj_class(object);
}
/* what a singleton class is the class of, any other value itself */
VALUE sp_cext_attached(VALUE klass) {
    if(sp_cext_live)return klass;
    sp_RbVal value=sp_cext_rbval(klass);
    if(value.tag!=SP_TAG_CLASS || value.cls_id==SP_CLASS_BY_NAME || !sp_sclass_id_p(value.v.i))return klass;
    return sp_cext_value(sp_box_class((sp_Class){sp_sclass_base_id(value.v.i),NULL}));
}
const char *rb_class2name(VALUE klass) {
    sp_RbVal value=sp_cext_rbval(klass);
    /* CRuby skips singleton classes. A modeled class/module singleton's
     * real ancestor is Class/Module, not the attached object's class name. */
    if(!sp_cext_live && value.tag==SP_TAG_CLASS && sp_sclass_id_p(value.cls_id)) {
        sp_Class attached={sp_sclass_base_id(value.cls_id),NULL};
        return sp_class_is_module_fn && sp_class_is_module_fn(attached) ? "Module" : "Class";
    }
    return class_name(klass);
}
/* what a TypeError calls the value */
static const char *type_word(VALUE value) {
    return value==Qnil ? "nil" : value==Qtrue ? "true" : value==Qfalse ? "false" : rb_class2name(rb_obj_class(value));
}
static VALUE lookup(const char *name) {
    if (!sp_cext_class_lookup_fn) sp_raise_cls("RuntimeError", "C extension class hook is missing");
    return sp_cext_value(sp_cext_class_lookup_fn(name));
}
/* Paths the running Init has defined, so rb_const_defined answers as the
 * recorder did: from the extension's own definitions and the builtins it
 * knows, never from the program's Ruby state. */
typedef struct {
    char *path;
    long slot;
    sp_cext_extension *owner;
} InitPath;
static InitPath *init_paths;
static size_t init_path_count, init_path_cap;
static char *qualified(VALUE outer, const char *name) {
    const char *parent = class_name(outer);
    size_t len = strlen(parent) + strlen(name) + 3;
    char *full = malloc(len); if (!full) rb_raise(rb_eNoMemError, "class name allocation failed");
    if (!strcmp(parent, "Object")) snprintf(full, len, "%s", name);
    else snprintf(full, len, "%s::%s", parent, name);
    return full;
}
static void init_path(const char *path, long slot) {
    if (!binding) return;
    char *copy = strdup(path);
    if (!copy) rb_raise(rb_eNoMemError, "C extension Init path allocation failed");
    if (init_path_count == init_path_cap) {
        size_t ncap = init_path_cap ? init_path_cap * 2 : 16;
        if (ncap < init_path_cap || ncap > SIZE_MAX / sizeof(*init_paths)) {
            free(copy);
            rb_raise(rb_eNoMemError, "C extension Init path allocation failed");
        }
        InitPath *next = realloc(init_paths, ncap * sizeof(*init_paths));
        if (!next) { free(copy); rb_raise(rb_eNoMemError, "C extension Init path allocation failed"); }
        init_paths = next;
        init_path_cap = ncap;
    }
    init_paths[init_path_count++] = (InitPath){ copy, slot, binding };
}
static VALUE define_path(const char *full) { init_path(full, -1); return lookup(full); }
static VALUE define_under(VALUE outer, const char *name) {
    char *full = qualified(outer, name);
    VALUE v = define_path(full); free(full); return v;
}
VALUE rb_define_class(const char *name, VALUE superclass) { if(sp_cext_live)return sp_cext_live->define_class(rb_cObject,name,superclass,0); return define_path(name); }
VALUE rb_define_class_under(VALUE outer, const char *name, VALUE superclass) { if(sp_cext_live)return sp_cext_live->define_class(outer,name,superclass,0); return define_under(outer,name); }
VALUE rb_define_module(const char *name) { if(sp_cext_live)return sp_cext_live->define_class(rb_cObject,name,Qnil,1); return define_path(name); }
VALUE rb_define_module_under(VALUE outer, const char *name) { if(sp_cext_live)return sp_cext_live->define_class(outer,name,Qnil,1); return define_under(outer,name); }
/* Class.new in Init is the class the recorder named for it, in creation
 * order (tools/cext/recorder.c rb_class_new) */
VALUE rb_class_new(VALUE superclass) {
    if (sp_cext_live) return sp_cext_live->class_new(superclass);
    if (!binding || !binding->name) rb_raise(rb_eNotImpError, "Class.new in a C extension outside its Init is not supported");
    char name[256];
    snprintf(name, sizeof name, "SpinelCextAnonymous_%s_%zu", binding->name, next_anonymous++);
    return define_path(name);
}
/* the Struct classes Init defined and how many members each has, which rb_struct_new takes */
typedef struct StructClass { VALUE klass; int members; struct StructClass *next; } StructClass;
static StructClass *struct_classes;
VALUE rb_struct_define(const char *name, ...) {
    if (name) rb_raise(rb_eNotImpError, "a named Struct under Struct:: is not supported");
    StructClass *s = malloc(sizeof *s);
    if (!s) rb_raise(rb_eNoMemError, "Struct definition allocation failed");
    va_list ap; va_start(ap, name);
    for (s->members = 0; va_arg(ap, const char *); s->members++) {}
    va_end(ap);
    s->klass = rb_class_new(rb_cObject);
    s->next = struct_classes; struct_classes = s;
    return s->klass;
}
VALUE rb_struct_new(VALUE klass, ...) {
    for (StructClass *s = struct_classes; s; s = s->next) {
        if (s->klass != klass) continue;
        VALUE values[15];
        if (s->members > 15) break;
        va_list ap; va_start(ap, klass);
        for (int i = 0; i < s->members; i++) values[i] = va_arg(ap, VALUE);
        va_end(ap);
        return rb_funcallv(klass, rb_intern("new"), s->members, values);
    }
    rb_raise(rb_eNotImpError, "rb_struct_new of a class rb_struct_define did not make, or of over 15 members");
}
/* A method and a constant get their value by the order Init binds them in,
 * so Init has to take the path it took in the recorder. */
static void check_recorded(const char *what,const char *name,const char *const *names,size_t at) {
    const char *recorded=names ? names[at] : name;
    if(name==recorded || (name && recorded && !strcmp(name,recorded)))return;
    rb_raise(rb_eRuntimeError,"C extension Init defined the %s %s where its recorder saw %s",what,name ? name : "allocator",recorded ? recorded : "allocator");
}
static void bind_function(const char *name,VALUE (*fn)(ANYARGS)) {
    if (!binding || next_function >= binding->count)
        sp_raise_cls("RuntimeError", "C extension definitions outside Init are unsupported");
    check_recorded("method", name, binding->function_names, next_function);
    binding->functions[next_function++] = fn;
}
/* A definition outside Init, which a method of the extension makes when the program calls it: where the recorder saw it
 * (tools/cext-record.rb late_definitions), the function goes to the def the program has for it, and that def is made. */
static sp_cext_extension *late_extensions;
static int define_late(VALUE owner,const char *name,VALUE (*fn)(ANYARGS),int arity,int singleton) {
    if(binding || !late_extensions)return 0;
    const char *path=class_name(owner);
    for(sp_cext_extension *e=late_extensions;e;e=e->next_late)for(size_t i=0;i<e->late_count;i++) {
        const sp_cext_late *l=&e->late[i];
        if(l->singleton!=singleton || l->arity!=arity || strcmp(l->name,name) || strcmp(l->owner,path))continue;
        e->functions[l->slot]=fn;
        sp_cext_code(l->define,Qnil,0,NULL);
        return 1;
    }
    return 0;
}
static void define_method(VALUE owner,const char *name,VALUE (*fn)(ANYARGS),int arity,int singleton,int visibility) {
    if(sp_cext_live)sp_cext_live->define_method(owner,name,fn,arity,singleton,visibility);
    else if(!define_late(owner,name,fn,arity,singleton))bind_function(name,fn);
}
void rb_define_method(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) { define_method(o,n,f,a,0,SP_CEXT_PUBLIC); }
void rb_define_private_method(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) { define_method(o,n,f,a,0,SP_CEXT_PRIVATE); }
void rb_define_protected_method(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) { define_method(o,n,f,a,0,SP_CEXT_PROTECTED); }
void rb_define_singleton_method(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) { define_method(o,n,f,a,1,SP_CEXT_PUBLIC); }
void rb_define_module_function(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) {
    /* (outside Init one of the two is declared) */
    if(!sp_cext_live && (define_late(o,n,f,a,1) || define_late(o,n,f,a,0)))return;
    rb_define_private_method(o,n,f,a);rb_define_singleton_method(o,n,f,a);
}
void rb_define_alloc_func(VALUE o,VALUE (*fn)(VALUE)) {
    if(sp_cext_live)sp_cext_live->define_alloc(o,fn);
    else bind_function(NULL,(VALUE (*)(ANYARGS))fn);
}
/* in a compiled program the recorder's declarations made these already */
void rb_define_alias(VALUE o,const char *n,const char *old) { if(sp_cext_live)sp_cext_live->define_alias(o,n,old); }
void rb_define_attr(VALUE o,const char *n,int r,int w) { if(sp_cext_live)sp_cext_live->define_attr(o,n,r,w); }
void rb_include_module(VALUE o,VALUE m) { if(sp_cext_live)sp_cext_live->include_module(o,m,0); }
void rb_extend_object(VALUE o,VALUE m) { if(sp_cext_live)sp_cext_live->include_module(o,m,1); }
void sp_cext_prepend_module(VALUE o,VALUE m) {
    (void)o;(void)m;
    if(!binding)sp_raise_cls("RuntimeError","C extension definitions outside Init are unsupported");
}
VALUE sp_cext_call_super(int argc,const VALUE *argv) {
    (void)argc;(void)argv;
    rb_raise(rb_eNotImpError,"rb_call_super is not supported in a compiled program");
}
void rb_undef_method(VALUE o,const char *n) { if(sp_cext_live)sp_cext_live->undef_method(o,n); }
void rb_undef_alloc_func(VALUE o) { if(sp_cext_live)sp_cext_live->define_alloc(o,NULL); }
/* (the recorder's builtins, tools/cext/recorder.c) */
static const char *const recorder_builtins[] = {"BasicObject","Object","Class","Module","Kernel","String","Array","Hash",
    "Integer","Float","IO","Exception","StandardError","RuntimeError","TypeError","ArgumentError","RangeError",
    "NoMemoryError","SystemCallError","NotImplementedError","Symbol","Numeric","EOFError",
    "FrozenError",
#define NAME(variable,name,module) name,
    SP_CEXT_CLASSES(NAME)
#undef NAME
    NULL};
int sp_cext_init_running(void) { return binding!=NULL; }
int sp_cext_const_defined_in_init(VALUE outer,const char *name) {
    if(sp_cext_live)return sp_cext_live->const_defined(outer,name);
    if(!binding)return -1;
    for(int i=0;recorder_builtins[i];i++)if(!strcmp(recorder_builtins[i],name))return 1;
    char *full=qualified(outer,name);int found=0;
    for(size_t i=0;i<init_path_count && !found;i++)found=!strcmp(init_paths[i].path,full);
    free(full);return found;
}
void rb_define_const(VALUE o,const char *n,VALUE v) {
    if(sp_cext_live) { sp_cext_live->const_set(o,n,v);return; }
    if(!binding || next_constant>=binding->constant_count)sp_raise_cls("RuntimeError","C constant definitions outside Init are unsupported");
    check_recorded("constant",n,binding->constant_names,next_constant);
    char *full=qualified(o,n);init_path(full,(long)next_constant);free(full);
    binding->constants[next_constant]=v;
    VALUE *address=&binding->constants[next_constant++];
    if(sp_cext_register_address(address))init_roots->addresses[init_roots->count++]=address;
}
void sp_cext_builtins_init(void) {
    sp_cext_exceptions_init();
#define BUILTIN(var,name) do { var=lookup(name);rb_gc_register_address(&var); } while(0)
    BUILTIN(rb_mKernel, "Kernel");
    BUILTIN(rb_cBasicObject,"BasicObject");BUILTIN(rb_cObject,"Object");
    BUILTIN(rb_cClass,"Class");BUILTIN(rb_cModule,"Module");
    BUILTIN(rb_cString,"String");BUILTIN(rb_cArray,"Array");
    BUILTIN(rb_cHash,"Hash");BUILTIN(rb_cInteger,"Integer");
    BUILTIN(rb_cFloat,"Float");BUILTIN(rb_cIO,"IO");
    BUILTIN(rb_cSymbol,"Symbol");BUILTIN(rb_cNumeric,"Numeric");
#define CLASS(variable,name,module) BUILTIN(variable,name);
    SP_CEXT_CLASSES(CLASS)
#undef CLASS
#undef BUILTIN
}
static void sp_cext_init_locked(sp_cext_extension *extension) {
    if (extension->initialized) return;
    sp_cext_builtins_init();
    VALUE **addresses=extension->constant_count?malloc(extension->constant_count*sizeof(*addresses)):NULL;
    if(extension->constant_count && !addresses)rb_raise(rb_eNoMemError,"C extension Init root allocation failed");
    volatile InitRoots journal={addresses,0};
    volatile InitRoots *previous_roots=init_roots;
    sp_cext_arena_mark mark=sp_cext_arena_enter();
    sp_cext_extension *previous=binding;
    size_t previous_function=next_function, previous_constant=next_constant, previous_anonymous=next_anonymous;
    int roots=sp_gc_nroots;
    volatile size_t previous_paths=init_path_count;
    jmp_buf frame;
    if(setjmp(frame)!=0) {
        CextExit left=cext_exit_take();
        sp_exc_disarm();
        for(size_t i=0;i<journal.count;i++) {
            rb_gc_unregister_address(addresses[i]);*addresses[i]=Qnil;
        }
        init_roots=previous_roots;free(addresses);binding=previous;
        next_function=previous_function;next_constant=previous_constant;next_anonymous=previous_anonymous;
        while(init_path_count>previous_paths)free(init_paths[--init_path_count].path);
        sp_cext_arena_restore(mark);sp_gc_nroots=roots;
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    init_roots=&journal;binding=extension;next_function=0;next_constant=0;next_anonymous=0;extension->init();
    /* (a method is bound to its function by the order of registration alone) */
    if(next_function!=extension->count || next_constant!=extension->constant_count)
        rb_raise(rb_eRuntimeError,"C extension Init defined %d methods and %d constants, its recorder saw %d and %d",
                 (int)next_function,(int)next_constant,(int)extension->count,(int)extension->constant_count);
    sp_exc_disarm();init_roots=previous_roots;free(addresses);binding=previous;
    while(init_path_count>previous_paths)free(init_paths[--init_path_count].path);
    next_function=previous_function;next_constant=previous_constant;next_anonymous=previous_anonymous;
    extension->initialized=1;
    if(extension->late_count) { extension->next_late=late_extensions;late_extensions=extension; }
    sp_cext_arena_restore(mark);
}
sp_cext_data *sp_cext_data_of(VALUE object) {
    if(SPECIAL_CONST_P(object))return NULL;
    sp_RbVal r=sp_cext_rbval(object);
    if(sp_cext_live)return sp_cext_live->data(r);
    if(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_OBJECT)return sp_cext_object_data(r);
    if(r.tag!=SP_TAG_OBJ || r.cls_id<0 || !r.v.p || !sp_cext_data_class_fn || !sp_cext_data_class_fn(r.cls_id))return NULL;
    /* (an instance that Ruby allocated, CEXT_PLAIN_ALLOCATOR) */
    if(!((sp_cext_data *)r.v.p)->cext_type)return NULL;
#ifdef SP_CEXT_DIRECT
    /* an inline DATA_PTR or TypedData_Get_Struct reads the next object of this class in place */
    sp_cext_data_classes[(uint32_t)r.cls_id % SP_CEXT_DATA_CLASS_SLOTS] = (uint32_t)r.cls_id + 1;
#endif
    return r.v.p;
}
static sp_cext_data *data_object(VALUE object) {
    sp_cext_data *data=sp_cext_data_of(object);
    if(!data)rb_raise(rb_eTypeError,"wrong argument type %s (expected %s)",type_word(object),"Data");
    return data;
}
static VALUE dispatch(int, const char *, VALUE, int, const VALUE *, sp_Proc *);
VALUE rb_obj_alloc(VALUE klass) {
    if(sp_cext_live)return sp_cext_live->obj_alloc(klass);
    rb_check_type(klass,T_CLASS);
    if(!strcmp(class_name(klass),"Object"))return sp_cext_value(sp_cext_plain_object_new());
    sp_RbVal value=sp_cext_rbval(klass);
    if(value.tag==SP_TAG_CLASS && value.cls_id>=0 && sp_cext_data_class_fn && sp_cext_data_class_fn(value.cls_id))
        return sp_cext_value(sp_box_obj(sp_cext_class_alloc_fn(value.cls_id),value.cls_id));
    if(value.tag==SP_TAG_CLASS && value.cls_id>=0)
        return dispatch(CEXT_ALLOCATE,"allocate",klass,0,NULL,NULL);
    rb_raise(rb_eTypeError,"class has no C extension allocation hook");
}
VALUE rb_data_typed_object_wrap(VALUE klass,void *data,const rb_data_type_t *type) {
    if(!klass)klass=rb_cObject;   /* (an object hidden from Ruby, which the C keeps to itself) */
    sp_RbVal k=sp_cext_rbval(klass);
    if(sp_cext_live) {
        VALUE object=sp_cext_value(sp_cext_live->data_new(k));
        sp_cext_data *o=data_object(object);
        o->cext_data=data; o->cext_type=type;
        if(!type || !(type->flags&RUBY_TYPED_WB_PROTECTED))sp_gc_pin_remembered(sp_cext_rbval(object).v.p);
        return object;
    }
    if(k.tag==SP_TAG_CLASS && !strcmp(class_name(klass),"Object")) {
        k=sp_cext_object_data_new();
        sp_cext_data *o=sp_cext_object_data(k); o->cext_data=data; o->cext_type=type;
        if(!type || !(type->flags&RUBY_TYPED_WB_PROTECTED))sp_gc_pin_remembered(k.v.p);
        return sp_cext_value(k);
    }
    if(k.tag!=SP_TAG_CLASS || k.cls_id==SP_CLASS_BY_NAME || !sp_cext_object_alloc_fn ||
       !sp_cext_data_class_fn || !sp_cext_data_class_fn((int)k.v.i)) rb_raise(rb_eTypeError,"class has no TypedData layout");
    void *ptr=sp_cext_object_alloc_fn((int)k.v.i);
    sp_cext_data *o=ptr; o->cext_data=data; o->cext_type=type;
    if(!(type->flags&RUBY_TYPED_WB_PROTECTED))sp_gc_pin_remembered(ptr);
    return sp_cext_value(sp_box_obj(ptr,(int)k.v.i));
}
void *rb_data_typed_object_zalloc(VALUE klass,size_t size,const rb_data_type_t *type,VALUE *value) {
    VALUE object=rb_data_typed_object_wrap(klass,NULL,type);
    void *data=calloc(1,size); if(!data)rb_raise(rb_eNoMemError,"TypedData allocation failed");
    data_object(object)->cext_data=data;
    *value=object;return data;
}
void *rb_check_typeddata(VALUE value,const rb_data_type_t *type) {
    sp_cext_data *o=sp_cext_data_of(value);
    if(o && sp_cext_data_is_kind_of(o,type))return o->cext_data;
    /* (an object of another type is named by that type, any other value by its class) */
    const char *actual=o && o->cext_type && o->cext_type->wrap_struct_name ? o->cext_type->wrap_struct_name : type_word(value);
    rb_raise(rb_eTypeError,"wrong argument type %s (expected %s)",actual,type->wrap_struct_name);
}
void *sp_cext_data_ptr(VALUE value) { return data_object(value)->cext_data; }
void **sp_cext_data_slot(VALUE value) { return &data_object(value)->cext_data; }
const rb_data_type_t *sp_cext_data_type(VALUE value) { return data_object(value)->cext_type; }
/* CRuby's float_out_of_range */
static void float_out_of_range(double d,const char *type) {
    char text[32];
    if(isnan(d))snprintf(text,sizeof text,"NaN");
    else if(isinf(d))snprintf(text,sizeof text,d<0?"-Inf":"Inf");
    else snprintf(text,sizeof text,"%-.10g",d);
    rb_raise(rb_eRangeError,"float %s out of range of %s",text,type);
}
int sp_cext_rational_to_int, sp_cext_complex_to_int;
static VALUE dispatch(int, const char *, VALUE, int, const VALUE *, sp_Proc *);
/* a Rational or a Complex as its to_int answers, the program's own where it defines one; any other value as it is */
static sp_RbVal integer_part(VALUE value) {
    sp_RbVal number=sp_cext_rbval(value);
    if(number.tag!=SP_TAG_OBJ)return number;
    int complex=number.cls_id==SP_BUILTIN_COMPLEX;
    if(!complex && number.cls_id!=SP_BUILTIN_RATIONAL && number.cls_id!=SP_BUILTIN_BIG_RATIONAL)return number;
    const char *name=complex ? "Complex" : "Rational";
    int route=complex ? sp_cext_complex_to_int : sp_cext_rational_to_int;
    if(route==SP_CEXT_TO_INT_BUILTIN)return sp_cext_integer_part(number);
    if(route==SP_CEXT_TO_INT_NONE)return number;
    if(route==SP_CEXT_TO_INT_REFUSED)
        rb_raise(rb_eNotImpError,"converting a %s is supported only where the program's to_int is a def in the class's body",name);
    VALUE converted=dispatch(0,"to_int",value,0,NULL,NULL);
    number=sp_cext_rbval(converted);
    if(number.tag!=SP_TAG_INT && number.tag!=SP_TAG_BIGINT)
        rb_raise(rb_eTypeError,"can't convert %s to Integer (%s#to_int gives %s)",name,name,rb_class2name(rb_obj_class(converted)));
    return number;
}
/* sp_cext_allocate is defined below with sp_cext_init and sp_cext_invoke. */
sp_RbVal sp_cext_duplicate(sp_RbVal value,int keep_frozen) {
    if(value.tag!=SP_TAG_OBJ || !value.v.p || value.cls_id<0 || !sp_cext_data_class_fn || !sp_cext_data_class_fn(value.cls_id))return value;
    if(sp_cext_live)return sp_cext_dispatch_fn(0,keep_frozen?"clone":"dup",value,0,NULL,NULL);
    value.cls_id=(int)((sp_cext_data *)value.v.p)->cls_id;
    SP_GC_ROOT_RBVAL(value);
    void *src=value.v.p;
    sp_gc_hdr *hdr=(sp_gc_hdr *)src-1;
    size_t size=hdr->size-sizeof(*hdr);
    void *ptr=sp_cext_class_alloc_fn(value.cls_id);SP_GC_ROOT(ptr);
    sp_cext_data *fresh=ptr;
    sp_cext_views_sync();   /* (initialize_copy) */
    void *data=fresh->cext_data;const rb_data_type_t *type=fresh->cext_type;
    memcpy(ptr,src,size);fresh->cext_data=data;fresh->cext_type=type;
    sp_RbVal copy=value;copy.v.p=ptr;
    if(sp_user_init_copy_hook_lib)sp_user_init_copy_hook_lib(copy,value,keep_frozen);
    if(keep_frozen && hdr->frozen)((sp_gc_hdr *)ptr-1)->frozen=1;
    return copy;
}
size_t sp_bigint_to_le_bytes(sp_Bigint *, unsigned char *, size_t);
/* NUM2LONG and NUM2INT answer as CRuby's rb_num2long / rb_num2int, with the
 * same messages; an object of the program converts through its to_int. */
long rb_num2long(VALUE value) {
    sp_RbVal number=integer_part(value);
    if(number.tag==SP_TAG_INT) {
        /* (a long of 32 bits beside a word of 64, on Windows) */
        if(number.v.i<LONG_MIN || number.v.i>LONG_MAX)rb_raise(rb_eRangeError,"bignum too big to convert into 'long'");
        return (long)number.v.i;
    }
    if(number.tag==SP_TAG_FLT) {
        double d=number.v.f;
        if(d<-(double)LONG_MIN && d>=(double)LONG_MIN)return (long)d;
        float_out_of_range(d,"integer");
    }
    if(number.tag==SP_TAG_BIGINT) {
        /* (-(2**63) fits and is held as a Bignum, its bit length one short of a long's) */
        sp_Bigint *b=(sp_Bigint *)number.v.p;
        if(sp_bigint_bit_length(b)<(intptr_t)(sizeof(long)*8)) {
            unsigned char bytes[8]={0};
            sp_bigint_to_le_bytes(b,bytes,sizeof bytes);
            unsigned long n=0;
            for(int i=(int)sizeof n-1;i>=0;i--)n=(n<<8)|bytes[i];
            return (long)(sp_bigint_sign(b)<0 ? 0UL-n : n);
        }
        rb_raise(rb_eRangeError,"bignum too big to convert into 'long'");
    }
    if(number.tag==SP_TAG_OBJ && number.cls_id>=0) { sp_cext_views_sync();return (long)sp_cext_object_to_int(number); }
    if(number.tag==SP_TAG_NIL)rb_raise(rb_eTypeError,"no implicit conversion from nil to integer");
    if(number.tag==SP_TAG_BOOL)rb_raise(rb_eTypeError,"no implicit conversion of %s into Integer",number.v.b?"true":"false");
    rb_raise(rb_eTypeError,"no implicit conversion of %s into Integer",rb_class2name(rb_obj_class(value)));
}
int rb_num2int(VALUE value) {
    long number=rb_num2long(value);
    if(number>INT_MAX)rb_raise(rb_eRangeError,"integer %ld too big to convert to 'int'",number);
    if(number<INT_MIN)rb_raise(rb_eRangeError,"integer %ld too small to convert to 'int'",number);
    return (int)number;
}
/* NUM2LL: CRuby's rb_num2ll names the kind it cannot convert */
long long rb_num2ll(VALUE value) {
    sp_RbVal number=integer_part(value);
    if(number.tag==SP_TAG_INT)return (long long)number.v.i;
    value=sp_cext_value(number);
    if(number.tag==SP_TAG_FLT && !(number.v.f<9223372036854775808.0 && number.v.f>=-9223372036854775808.0))
        float_out_of_range(number.v.f,"long long");
    if(number.tag==SP_TAG_NIL)rb_raise(rb_eTypeError,"no implicit conversion from nil");
    if(number.tag==SP_TAG_BOOL)rb_raise(rb_eTypeError,"no implicit conversion from boolean");
    if(sp_rbval_is_string(number))
        rb_raise(rb_eTypeError,"no implicit conversion from string");
    if(number.tag==SP_TAG_BIGINT && sp_bigint_bit_length((sp_Bigint *)number.v.p)>=64)
        rb_raise(rb_eRangeError,"bignum too big to convert into 'long long'");
    return (long long)rb_num2long(value);
}
short rb_num2short(VALUE value) {
    long number=rb_num2long(value);
    if(number>SHRT_MAX)rb_raise(rb_eRangeError,"integer %ld too big to convert to 'short'",number);
    if(number<SHRT_MIN)rb_raise(rb_eRangeError,"integer %ld too small to convert to 'short'",number);
    return (short)number;
}
unsigned short rb_num2ushort(VALUE value) {
    long number=rb_num2long(value);
    if(number>USHRT_MAX)rb_raise(rb_eRangeError,"integer %ld too big to convert to 'unsigned short'",number);
    if(number<SHRT_MIN)rb_raise(rb_eRangeError,"integer %ld too small to convert to 'unsigned short'",number);
    return (unsigned short)number;
}
/* NUM2CHR: a String's first byte, else the number's low byte, as CRuby's rb_num2char_inline */
char rb_num2chr(VALUE value) {
    if(RB_TYPE_P(value,T_STRING) && RSTRING_LEN(value)>=1)return RSTRING_PTR(value)[0];
    return (char)(rb_num2int(value)&0xff);
}
/* NUM2ULONG / NUM2ULL as CRuby's rb_num2ulong / rb_num2ull: a negative number
 * down to the signed minimum wraps, a Bignum or a Float up to the unsigned
 * maximum converts, past either end raises CRuby's RangeError */
static unsigned long long num2unsigned(VALUE value,const char *type) {
    sp_RbVal number=integer_part(value);
    if(number.tag==SP_TAG_INT)return (unsigned long long)(long long)number.v.i;
    value=sp_cext_value(number);
    if(number.tag==SP_TAG_NIL)rb_raise(rb_eTypeError,"no implicit conversion of nil into Integer");
    if(number.tag==SP_TAG_BIGINT) {
        sp_Bigint *b=(sp_Bigint *)number.v.p;
        int negative=sp_bigint_sign(b)<0;
        /* (a negative Bignum is a magnitude here: -(2**63), which a Bignum may hold, still wraps) */
        /* (the magnitude's size: -(2**64) has a bit length of 64) */
        if(rb_absint_size(value,NULL)>8)rb_raise(rb_eRangeError,"bignum too big to convert into '%s'",type);
        unsigned char bytes[8]={0};
        sp_bigint_to_le_bytes(b,bytes,sizeof bytes);
        unsigned long long n=0;
        for(int i=7;i>=0;i--)n=(n<<8)|bytes[i];
        if(!negative)return n;
        if(n>9223372036854775808ULL)rb_raise(rb_eRangeError,"bignum out of range of %s",type);
        return 0ULL-n;
    }
    if(number.tag==SP_TAG_FLT) {
        double d=number.v.f;
        if(d<9223372036854775808.0 && d>=-9223372036854775808.0)return (unsigned long long)(long long)d;
        if(d>=0 && d<18446744073709551616.0)return (unsigned long long)d;
        /* (CRuby names Integer for unsigned long here, the type for unsigned long long) */
        float_out_of_range(d,strcmp(type,"unsigned long") ? type : "integer");
    }
    return (unsigned long long)rb_num2long(value);
}
/* through unsigned long, as CRuby converts: a Bignum or a Float within that
 * range is refused as too big or too small, past it as out of range */
unsigned int rb_num2uint(VALUE value) {
    sp_RbVal number=integer_part(value);
    unsigned long long n=num2unsigned(sp_cext_value(number),"unsigned long");
    int negative=number.tag==SP_TAG_BIGINT ? sp_bigint_sign((sp_Bigint *)number.v.p)<0 :
                 number.tag==SP_TAG_FLT ? number.v.f<=-1.0 : (long long)n<0;
    if(negative && (long long)n<INT_MIN)rb_raise(rb_eRangeError,"integer %lld too small to convert to 'unsigned int'",(long long)n);
    if(!negative && n>UINT_MAX)rb_raise(rb_eRangeError,"integer %llu too big to convert to 'unsigned int'",n);
    return (unsigned int)n;
}
static sp_RbVal integer(VALUE value) {
    sp_RbVal number=sp_cext_rbval(value);
    if(number.tag!=SP_TAG_INT && number.tag!=SP_TAG_BIGINT)rb_raise(rb_eTypeError,"expected an Integer");
    return number;
}
int sp_cext_integer_sign(VALUE value) {
    sp_RbVal number=integer(value);
    if(number.tag==SP_TAG_BIGINT)return sp_bigint_sign((sp_Bigint *)number.v.p);
    return number.v.i<0 ? -1 : number.v.i>0;
}
size_t rb_absint_size(VALUE value,int *leading_zero_bits) {
    sp_RbVal number=integer(value);
    size_t size;
    unsigned char top=0;
    if(number.tag==SP_TAG_BIGINT) {
        sp_Bigint *b=(sp_Bigint *)number.v.p;
        /* (the bit length of a negative one is that of its magnitude less one) */
        size_t room=(size_t)sp_bigint_bit_length(b)/8+2;
        unsigned char *bytes=calloc(room,1);
        if(!bytes)rb_raise(rb_eNoMemError,"Integer size allocation failed");
        sp_bigint_to_le_bytes(b,bytes,room);
        for(size=room;size && !bytes[size-1];size--);
        if(size)top=bytes[size-1];
        free(bytes);
    }
    else {
        uint64_t magnitude=number.v.i<0 ? 0-(uint64_t)number.v.i : (uint64_t)number.v.i;
        for(size=0;magnitude;size++,magnitude>>=8)top=(unsigned char)magnitude;
    }
    if(leading_zero_bits) {
        int zeros=0;
        if(size)while(!(top & (0x80>>zeros)))zeros++;
        *leading_zero_bits=zeros;
    }
    return size;
}
long long rb_big2ll(VALUE value) {
    sp_RbVal number=integer(value);
    if(number.tag==SP_TAG_INT)return (long long)number.v.i;
    int leading,negative=sp_cext_integer_sign(value)<0;
    size_t size=rb_absint_size(value,&leading);
    unsigned long long low=0;
    if(size<=8) {
        unsigned char bytes[8]={0};
        sp_bigint_to_le_bytes((sp_Bigint *)number.v.p,bytes,sizeof bytes);
        for(int i=7;i>=0;i--)low=(low<<8)|bytes[i];
    }
    if(size>8 || low>(unsigned long long)INT64_MAX+(negative ? 1 : 0))
        rb_raise(rb_eRangeError,"bignum too big to convert into 'long long'");
    return negative ? (long long)(0ULL-low) : (long long)low;
}
unsigned long long rb_big2ull(VALUE value) { integer(value); return num2unsigned(value,"unsigned long long"); }
unsigned long rb_num2ulong(VALUE value) {
    unsigned long long n=num2unsigned(value,"unsigned long");
    if(n>ULONG_MAX && !((long long)n<0 && (long long)n>=LONG_MIN))
        rb_raise(rb_eRangeError,"bignum too big to convert into 'unsigned long'");
    return (unsigned long)n;
}
unsigned long long rb_num2ull(VALUE value) { return num2unsigned(value,"unsigned long long"); }
VALUE rb_ull2inum(unsigned long long number) {
    if(number<=(unsigned long long)INT64_MAX)return sp_cext_value(sp_box_int((int64_t)number));
    /* past the word: twice its upper 63 bits, plus its low bit */
    sp_Bigint *half=sp_bigint_new_int((int64_t)(number>>1));SP_GC_ROOT(half);
    sp_Bigint *two=sp_bigint_new_int(2);SP_GC_ROOT(two);
    sp_Bigint *twice=sp_bigint_mul(half,two);SP_GC_ROOT(twice);
    sp_Bigint *bit=sp_bigint_new_int((int64_t)(number&1));SP_GC_ROOT(bit);
    return sp_cext_value(sp_box_bigint(sp_bigint_add(twice,bit)));
}
double rb_num2dbl(VALUE value) { return sp_cext_num2dbl(sp_cext_rbval(value)); }
/* CRuby's checks of the format of a pack or an unpack */
void sp_cext_pack_check(size_t numwords,size_t wordsize,size_t nails,int flags,int taken) {
    int word_order=flags & (INTEGER_PACK_MSWORD_FIRST|INTEGER_PACK_LSWORD_FIRST);
    int byte_order=flags & (INTEGER_PACK_MSBYTE_FIRST|INTEGER_PACK_LSBYTE_FIRST|INTEGER_PACK_NATIVE_BYTE_ORDER);
    if(flags & ~taken)rb_raise(rb_eArgError,"unsupported flags specified");
    if(!word_order){ if(numwords>1)rb_raise(rb_eArgError,"word order not specified"); }
    else if(word_order & (word_order-1))rb_raise(rb_eArgError,"unexpected word order");
    if(!byte_order)rb_raise(rb_eArgError,"byte order not specified");
    if(byte_order & (byte_order-1))rb_raise(rb_eArgError,"unexpected byte order");
    if(!wordsize)rb_raise(rb_eArgError,"invalid wordsize: %zu",wordsize);
    if(wordsize>SIZE_MAX/2)rb_raise(rb_eArgError,"too big wordsize: %zu",wordsize);
    if(wordsize<=nails/8)rb_raise(rb_eArgError,"too big nails: %zu",nails);
    if(SIZE_MAX/wordsize<numwords)rb_raise(rb_eArgError,"too big numwords * wordsize: %zu * %zu",numwords,wordsize);
}
/* n units of size bytes, the last one first */
static void bytes_reverse(unsigned char *p,size_t n,size_t size) {
    for(size_t i=0;i<n/2;i++)
        for(size_t j=0;j<size;j++) {
            unsigned char b=p[i*size+j];
            p[i*size+j]=p[(n-1-i)*size+j];
            p[(n-1-i)*size+j]=b;
        }
}
int rb_integer_pack(VALUE value,void *words,size_t numwords,size_t wordsize,size_t nails,int flags) {
    sp_RbVal number=sp_cext_rbval(value);
    if(number.tag!=SP_TAG_INT && number.tag!=SP_TAG_BIGINT)number=sp_cext_rbval(value=rb_to_int(value));
    sp_cext_pack_check(numwords,wordsize,nails,flags,INTEGER_PACK_MSWORD_FIRST|INTEGER_PACK_LSWORD_FIRST|INTEGER_PACK_MSBYTE_FIRST|
                       INTEGER_PACK_LSBYTE_FIRST|INTEGER_PACK_NATIVE_BYTE_ORDER|INTEGER_PACK_2COMP|INTEGER_PACK_FORCE_GENERIC_IMPLEMENTATION);
    if(nails)rb_raise(rb_eNotImpError,"rb_integer_pack does not support nail bits");
    int sign=sp_cext_integer_pack(number,words,numwords*wordsize,(flags & INTEGER_PACK_2COMP)!=0);
    int low_first=1;
    low_first=flags & INTEGER_PACK_NATIVE_BYTE_ORDER ? *(char *)&low_first : (flags & INTEGER_PACK_LSBYTE_FIRST)!=0;
    if(!low_first)for(size_t i=0;i<numwords;i++)bytes_reverse((unsigned char *)words+i*wordsize,wordsize,1);
    if(flags & INTEGER_PACK_MSWORD_FIRST)bytes_reverse(words,numwords,wordsize);
    return sign;
}
VALUE rb_obj_frozen_p(VALUE value) { return sp_cext_frozen(sp_cext_rbval(value)) ? Qtrue : Qfalse; }
const char *rb_obj_classname(VALUE value) { return rb_class2name(rb_obj_class(value)); }
VALUE rb_obj_is_kind_of(VALUE value,VALUE klass) {
    sp_RbVal k=sp_cext_rbval(klass);
    if(k.tag!=SP_TAG_CLASS)rb_raise(rb_eTypeError,"class or module required");
    /* (the program's own is_a answers for a module extended onto the object) */
    if(sp_poly_is_a_hook_lib && k.cls_id!=SP_CLASS_BY_NAME &&
       sp_poly_is_a_hook_lib(sp_cext_rbval(value),(sp_Class){k.cls_id,NULL}))return Qtrue;
    return rb_class_inherited_p(rb_obj_class(value),klass)==Qtrue ? Qtrue : Qfalse;
}
VALUE rb_class_inherited_p(VALUE a,VALUE b) {
    sp_RbVal x=sp_cext_rbval(a),y=sp_cext_rbval(b);
    if(x.tag!=SP_TAG_CLASS || y.tag!=SP_TAG_CLASS)rb_raise(rb_eTypeError,"compared with non class/module");
    if(!sp_class_cmp_fn)sp_raise_cls("RuntimeError","C extension class hook is missing");
    sp_RbVal order=sp_class_cmp_fn(x,y);
    return order.tag!=SP_TAG_INT ? Qnil : order.v.i<=0 ? Qtrue : Qfalse;
}
void rb_gc_mark_locations(const VALUE *start,const VALUE *end) {
    for(;start<end;start++)rb_gc_mark(*start);
}
VALUE rb_obj_freeze(VALUE value) { sp_cext_views_sync();(void)sp_cext_freeze(sp_cext_rbval(value));return value; }
/* rb_path2class: a class of the program or a builtin by its full name */
VALUE rb_path2class(const char *path) { return lookup(path); }
/* (the block of the method that calls it answers for an item that is not there, as Array#delete's does) */
VALUE rb_ary_delete(VALUE ary,VALUE item) {
    sp_RbVal found=sp_cext_rbval(item);
    sp_cext_views_sync();
    if(sp_cext_ary_delete(sp_cext_rbval(ary),&found))return sp_cext_value(found);
    return current_block?rb_yield(item):Qnil;
}
/* A value kept for the rest of the run: one more registered root */
static VALUE *permanent;
static size_t permanent_n,permanent_cap;
void rb_gc_register_mark_object(VALUE value) {
    if(SPECIAL_CONST_P(value))return;
    if(permanent_n==permanent_cap) {
        size_t n=permanent_cap?permanent_cap*2:16;
        VALUE *next=realloc(permanent,n*sizeof(*next));
        if(!next)rb_raise(rb_eNoMemError,"C extension root allocation failed");
        for(size_t i=0;i<permanent_n;i++)rb_gc_unregister_address(&permanent[i]);
        permanent=next;permanent_cap=n;
        for(size_t i=0;i<permanent_n;i++)rb_gc_register_address(&permanent[i]);
    }
    permanent[permanent_n]=value;rb_gc_register_address(&permanent[permanent_n++]);
}
/* RB_OBJ_WRITE / RB_OBJ_WRITTEN: the store into a data object's struct, and
 * the write barrier a generational collector needs for it */
void sp_cext_obj_written(VALUE object,VALUE value) {
    (void)value;
    sp_RbVal r=sp_cext_rbval(object);
    if(r.tag==SP_TAG_OBJ && r.v.p)sp_gc_wb(r.v.p);
}
VALUE sp_cext_obj_write(VALUE object,VALUE *slot,VALUE value) {
    *slot=value;sp_cext_obj_written(object,value);return value;
}
void *ruby_xmalloc(size_t size) {
    void *p=malloc(size?size:1);
    if(!p)rb_raise(rb_eNoMemError,"failed to allocate memory");
    return p;
}
char *ruby_strdup(const char *text) {
    size_t length=strlen(text)+1;
    char *copy=ruby_xmalloc(length);
    memcpy(copy,text,length);return copy;
}
void *ruby_xmalloc2(size_t count,size_t size) {
    if(size && count>SIZE_MAX/size)rb_raise(rb_eArgError,"malloc: possible integer overflow");
    return ruby_xmalloc(count*size);
}
void *ruby_xcalloc(size_t count,size_t size) {
    void *p=calloc(count?count:1,size?size:1);
    if(!p)rb_raise(rb_eNoMemError,"failed to allocate memory");
    return p;
}
void *ruby_xrealloc(void *pointer,size_t size) {
    void *p=realloc(pointer,size?size:1);
    if(!p)rb_raise(rb_eNoMemError,"failed to allocate memory");
    return p;
}
void *ruby_xrealloc2(void *pointer,size_t count,size_t size) {
    if(size && count>SIZE_MAX/size)rb_raise(rb_eArgError,"realloc: possible integer overflow");
    return ruby_xrealloc(pointer,count*size);
}
VALUE rb_sym2str(VALUE symbol) {
    if(!SYMBOL_P(symbol))rb_raise(rb_eTypeError,"expected a Symbol");
    return sp_cext_value(sp_cext_sym2str((sp_sym)SYM2ID(symbol)));
}
VALUE rb_str_plus(VALUE a,VALUE b) { return sp_cext_value(sp_cext_str_plus(sp_cext_rbval(a),sp_cext_rbval(b))); }
int rb_proc_arity(VALUE proc) {
    sp_RbVal r=sp_cext_rbval(proc);
    if(r.tag!=SP_TAG_OBJ || r.cls_id!=SP_BUILTIN_PROC || !r.v.p)rb_raise(rb_eTypeError,"expected a Proc");
    return (int)sp_proc_arity((sp_Proc *)r.v.p);
}
void rb_ext_ractor_safe(bool safe) { (void)safe; }
/* StringValue's conversion: what to_str answered (Qundef when the object has
 * no to_str), checked as CRuby's rb_string_value checks it */
VALUE sp_cext_check_convert(VALUE value,int type,const char *tname,const char *method,VALUE converted) {
    if(converted==Qnil || rb_type(converted)==type)return converted;
    const char *name=rb_class2name(rb_obj_class(value));
    rb_raise(rb_eTypeError,"can't convert %s to %s (%s#%s gives %s)",name,tname,name,method,rb_class2name(rb_obj_class(converted)));
}
VALUE sp_cext_obj_as_string(VALUE value,VALUE converted) {
    if(rb_type(converted)==T_STRING)return converted;
    char text[512];
    snprintf(text,sizeof text,"#<%s:%p>",rb_class2name(rb_obj_class(value)),(void *)value);
    return rb_utf8_str_new_cstr(text);
}
VALUE sp_cext_to_str(VALUE value,VALUE converted) {
    const char *name=type_word(value);
    if(converted==Qundef)rb_raise(rb_eTypeError,"no implicit conversion of %s into String",name);
    if(rb_type(converted)!=T_STRING)
        rb_raise(rb_eTypeError,"can't convert %s to String (%s#to_str gives %s)",name,name,rb_class2name(rb_obj_class(converted)));
    return converted;
}
/* rb_scan_args: leading mandatory and optional counts, a rest `*`, trailing
 * mandatory, `:` for keywords (taken as a trailing Hash) and `&` for the
 * block, as CRuby's format reads */
static int scan_args(int argc,const VALUE *argv,const char *fmt,va_list ap) {
    const char *p=fmt;
    int lead=0,opt=0,rest=0,trail=0,kw=0,blk=0;
    if(*p>='0' && *p<='9')lead=*p++-'0';
    if(*p>='0' && *p<='9')opt=*p++-'0';
    if(*p=='*') { rest=1;p++; }
    if(*p>='0' && *p<='9')trail=*p++-'0';
    if(*p==':') { kw=1;p++; }
    if(*p=='&') { blk=1;p++; }
    if(*p)rb_raise(rb_eNotImpError,"rb_scan_args format \"%s\" is not supported",fmt);
    VALUE keywords=Qnil;
    /* (a copy: rb_get_kwargs takes keys out) */
    if(kw && argc>lead+trail && rb_type(argv[argc-1])==T_HASH)keywords=rb_hash_dup(argv[--argc]);
    int min=lead+trail;
    if(argc<min || (!rest && argc>min+opt)) {
        if(rest)rb_raise(rb_eArgError,"wrong number of arguments (given %d, expected %d+)",argc,min);
        if(opt)rb_raise(rb_eArgError,"wrong number of arguments (given %d, expected %d..%d)",argc,min,min+opt);
        rb_raise(rb_eArgError,"wrong number of arguments (given %d, expected %d)",argc,min);
    }
    int i=0;
    for(int k=0;k<lead;k++) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=argv[i];i++; }
    int avail=argc-min;
    for(int k=0;k<opt;k++) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=k<avail?argv[i]:Qnil;if(k<avail)i++; }
    if(rest) {
        VALUE *v=va_arg(ap,VALUE *);
        int n=argc-i-trail;
        VALUE list=rb_ary_new_from_values(n,n?argv+i:NULL);
        i+=n;if(v)*v=list;
    }
    for(int k=0;k<trail;k++) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=argv[i];i++; }
    if(kw) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=keywords; }
    if(blk) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=rb_block_given_p()?rb_block_proc():Qnil; }
    return argc;
}
int rb_scan_args(int argc,const VALUE *argv,const char *fmt,...) {
    va_list ap;va_start(ap,fmt);int n=scan_args(argc,argv,fmt,ap);va_end(ap);return n;
}
/* (keywords are the last Hash whichever way the caller names them: the call does not tell them apart) */
int rb_scan_args_kw(int flag,int argc,const VALUE *argv,const char *fmt,...) {
    (void)flag;va_list ap;va_start(ap,fmt);int n=scan_args(argc,argv,fmt,ap);va_end(ap);return n;
}
int rb_type(VALUE value) {
    if(value==Qundef)return T_UNDEF;
    sp_RbVal v=sp_cext_rbval(value);
    if(sp_cext_live)return sp_cext_type(v,sp_cext_data_class_fn);
    /* or an instance of a class a bundled package writes in Ruby and CRuby in C, a BigDecimal or a Date */
    return sp_cext_data_of(value) ? T_DATA : sp_cext_type(v,sp_cext_c_class_fn);
}
/* CRuby's builtin_types names for Check_Type's message */
static const char *type_name(int type) {
    switch(type) {
    case T_NIL: return "nil"; case T_OBJECT: return "Object"; case T_CLASS: return "Class";
    case T_MODULE: return "Module"; case T_FLOAT: return "Float"; case T_STRING: return "String";
    case T_REGEXP: return "Regexp"; case T_ARRAY: return "Array"; case T_FIXNUM: return "Integer";
    case T_HASH: return "Hash"; case T_STRUCT: return "Struct"; case T_BIGNUM: return "Integer";
    case T_FILE: return "File"; case T_TRUE: return "true"; case T_FALSE: return "false";
    case T_SYMBOL: return "Symbol"; case T_DATA: return "Data"; case T_MATCH: return "MatchData";
    case T_RATIONAL: return "Rational"; case T_COMPLEX: return "Complex";
    default: return "unknown";
    }
}
void rb_check_type(VALUE value,int type) {
    sp_RbVal object=sp_cext_rbval(value);
    if(type==T_STRING && sp_rbval_is_string(object))return;
    if(type==T_ARRAY && object.tag==SP_TAG_OBJ && object.cls_id<0 && rb_type(value)==T_ARRAY)return;
    int actual=rb_type(value);
    /* a String or Array subclass: C could not use it as one */
    if(actual==type && (type==T_STRING || type==T_ARRAY))rb_raise(rb_eTypeError,"unexpected C extension argument type");
    if(actual==type)return;
    const char *name=type_word(value);
    rb_raise(rb_eTypeError,"wrong argument type %s (expected %s)",name,type_name(type));
}
VALUE rb_ll2inum(long long number) { return sp_cext_value(sp_box_int(number)); }
VALUE rb_float_new(double number) { return sp_cext_value(sp_box_float(number)); }
/* the extension is about to write the bytes: what was cached of them is dropped now */
static inline void cext_mark_str_ext_writable(sp_String *s) {
    sp_str_hdr *h=(sp_str_hdr *)sp_fd_base(s->data);
#ifdef SP_THREADS
    SP_ATOMIC_FETCH_OR(&h->size,SP_STR_SIZE_EXT_WRITABLE,__ATOMIC_RELEASE);
#else
    h->size|=SP_STR_SIZE_EXT_WRITABLE;
#endif
}
static sp_String *cext_str_alloc(const char *s,long len,long cap_hint,int binary) {
    if(len<0)rb_raise(rb_eArgError,"negative string size");
    uint64_t max_u64=(uint64_t)(SIZE_MAX-sizeof(sp_String)-SP_FD_OVH-16)/2;
    if(max_u64>(uint64_t)(INT64_MAX/2-64))max_u64=(uint64_t)(INT64_MAX/2-64);
    size_t max_len=(size_t)max_u64;
    if((size_t)len>max_len)rb_raise(rb_eArgError,"string size too large");
    if(cap_hint<len)cap_hint=len;
    if((size_t)cap_hint>max_len)rb_raise(rb_eArgError,"string size too big");
    int64_t cap=(int64_t)cap_hint*2+16;
    size_t inline_sz=sizeof(sp_String)+SP_FD_OVH+(size_t)cap;
    if(inline_sz<=SP_FD_INLINE_MAX) {
        char tmp[SP_FD_INLINE_MAX];
        if(len && s)memcpy(tmp,s,(size_t)len);
        sp_String *str=(sp_String *)sp_gc_alloc(inline_sz,NULL,NULL);
        char *data=sp_fd_setup((char *)(str+1));
        if(len) {
            if(s)memcpy(data,tmp,(size_t)len);
            else memset(data,0,(size_t)len);
        }
        data[len]=0;
        str->len=len;str->cap=cap;str->data=data;str->binary=(unsigned)(binary!=0);
        sp_fd_own(str);
        if(!s)cext_mark_str_ext_writable(str);
        sp_fd_publish(str);
        return str;
    }
    char *raw=sp_fd_alloc(SP_FD_OVH+(size_t)cap);
    if(!raw)rb_raise(rb_eNoMemError,"string allocation failed");
    char *data=sp_fd_setup(raw);
    if(len) {
        if(s)memcpy(data,s,(size_t)len);
        else memset(data,0,(size_t)len);
    }
    data[len]=0;
    sp_String *str=(sp_String *)sp_gc_alloc(sizeof(sp_String),sp_String_fin,NULL);
    str->len=len;str->cap=cap;str->data=data;str->binary=(unsigned)(binary!=0);
    sp_fd_own(str);
    {
        sp_gc_hdr *h=(sp_gc_hdr *)((char *)str-sizeof(sp_gc_hdr));
        h->size+=(size_t)str->cap+SP_FD_OVH;
        sp_gc_bytes_add((size_t)str->cap+SP_FD_OVH);
    }
    if(!s)cext_mark_str_ext_writable(str);
    sp_fd_publish(str);
    return str;
}
static VALUE cext_str_new(const char *s,long len,int binary) {
    return sp_cext_value(sp_box_obj(cext_str_alloc(s,len,len,binary),SP_BUILTIN_STRBUF));
}
VALUE rb_str_new(const char *s,long len) { return cext_str_new(s,len,1); }
static long cstr_len(const char *s) { if(!s)rb_raise(rb_eArgError,"NULL pointer given");return (long)strlen(s); }
VALUE rb_str_new_cstr(const char *s) { return rb_str_new(s,cstr_len(s)); }
void ruby_xfree(void *pointer) { free(pointer); }
void *sp_cext_allocv(VALUE *handle,size_t size,size_t count) {
    size_t alignment=_Alignof(max_align_t);
    if(size && count>((size_t)LONG_MAX-alignment)/size)rb_raise(rb_eArgError,"temporary allocation too large");
    /* The handle is pinned by the invocation arena even when C unwinds
     * through a Ruby exception before an explicit cleanup operation. */
    *handle=rb_str_new(NULL,(long)(size*count+alignment));
    uintptr_t pointer=(uintptr_t)RSTRING_PTR(*handle);
    return (void *)((pointer+alignment-1)/alignment*alignment);
}
/* the parts of `(1..9).step(2)`; 0 for anything else */
int sp_cext_sequence_parts(VALUE value,rb_arithmetic_sequence_components_t *parts) {
    sp_RbVal v=sp_cext_rbval(value);
    if(v.tag!=SP_TAG_OBJ || v.cls_id!=SP_BUILTIN_ENUMERATOR || !((sp_Enumerator *)v.v.p)->is_aseq)return 0;
    sp_Enumerator *sequence=v.v.p;
    parts->begin=sp_cext_value(sp_aseq_begin(sequence));
    parts->end=sp_cext_value(sp_aseq_end(sequence));
    parts->step=sp_cext_value(sp_aseq_step(sequence));
    parts->exclude_end=sp_aseq_exclude_end(sequence)!=0;
    return 1;
}
void *rb_alloc_tmp_buffer(volatile VALUE *handle,long length) {
    if(length<0)rb_raise(rb_eArgError,"negative buffer size (or size too big)");
    return sp_cext_allocv((VALUE *)handle,1,(size_t)length);
}
void *rb_alloc_tmp_buffer_with_count(volatile VALUE *handle,size_t length,size_t count) {
    (void)count;
    return sp_cext_allocv((VALUE *)handle,1,length);
}
void rb_free_tmp_buffer(volatile VALUE *handle) { *handle=Qnil; }
/* RBASIC(v): FL_USER* are the extension's own to set, so the record stays with the object, in the bytes of a String that
 * a hidden instance variable holds. The type and FL_FREEZE are the object's at this call; a write of those is dropped. */
struct RBasic *sp_cext_basic(VALUE v) {
    if(RB_SPECIAL_CONST_P(v))rb_raise(rb_eTypeError,"an immediate has no flags of its own");
    sp_sym name=(sp_sym)rb_intern("__spinel_flags");
    VALUE handle=sp_cext_value(sp_cext_hidden_get(sp_cext_rbval(v),name));
    int made=NIL_P(handle);
    struct RBasic *basic;
    if(made) {
        basic=sp_cext_allocv(&handle,sizeof(*basic),1);
        sp_cext_hidden_put(sp_cext_rbval(v),name,sp_cext_rbval(handle));
    }
    else basic=(struct RBasic *)(((uintptr_t)RSTRING_PTR(handle)+_Alignof(max_align_t)-1)/_Alignof(max_align_t)*_Alignof(max_align_t));
    VALUE kept=made ? 0 : basic->flags&FL_USER_MASK,klass=rb_obj_class(v);
    basic->flags=kept|(VALUE)rb_type(v)|(OBJ_FROZEN(v) ? FL_FREEZE : 0);
    memcpy((void *)&basic->klass,&klass,sizeof(klass));
    return basic;
}
void sp_cext_flags_change(VALUE v,VALUE set,VALUE unset) {
    if(((set|unset)&~FL_USER_MASK)!=0)rb_raise(rb_eNotImpError,"only the FL_USER flags of an object can be set");
    struct RBasic *basic=sp_cext_basic(v);
    basic->flags=(basic->flags&~unset)|set;
}
/* Encoding.list: an encoding's index is its place there, as in CRuby. A String
 * of the program answers UTF-8 (US-ASCII reads as UTF-8), ASCII-8BIT, or the
 * encoding its bytes carry the name of (sp_str_encoding_mode_of). */
static sp_String *string(VALUE value);
extern const char *sp_str_encode(const char *,int,sp_RbVal,sp_RbVal,sp_RbVal,sp_RbVal,sp_RbVal);
static struct sp_cext_encoding encodings[]={
#include "sp_encoding_list.h"
};
enum { ENCODINGS=sizeof encodings/sizeof encodings[0] };
static rb_encoding *const ascii8bit=&encodings[0],*const utf8=&encodings[1],*const usascii=&encodings[2],
    *const utf16be=&encodings[3],*const utf16le=&encodings[4],*const latin1=&encodings[22];
rb_encoding *rb_ascii8bit_encoding(void) { return ascii8bit; }
rb_encoding *rb_utf8_encoding(void) { return utf8; }
rb_encoding *rb_usascii_encoding(void) { return usascii; }
int rb_enc_to_index(rb_encoding *encoding) { return encoding ? (int)(encoding-encodings) : -1; }
int rb_ascii8bit_encindex(void) { return rb_enc_to_index(ascii8bit); }
int rb_utf8_encindex(void) { return rb_enc_to_index(utf8); }
int rb_usascii_encindex(void) { return rb_enc_to_index(usascii); }
rb_encoding *rb_default_internal_encoding(void) { return NULL; }
rb_encoding *rb_enc_from_index(int index) { return index>=0 && index<(int)ENCODINGS ? &encodings[index] : NULL; }
int rb_enc_find_index(const char *name) {
    const char *canonical=sp_encoding_canon_name(name);
    for(int i=0;canonical && i<(int)ENCODINGS;i++)if(!strcmp(encodings[i].name,canonical))return i;
    return -1;
}
static const char *string_bytes(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    if(sp_rbval_is_string(r))return sp_rbval_string_bytes(r);
    rb_raise(rb_eTypeError,"expected a String");
}
/* of a String, a Symbol, a Regexp or an Encoding itself; NULL and -1 for a value that has none */
rb_encoding *rb_enc_get(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    if(r.tag==SP_TAG_ENCODING)return rb_enc_from_index(rb_enc_find_index(r.v.s));
    if(!sp_rbval_is_string(r)) {
        int type=rb_type(value);
        return type==T_SYMBOL || type==T_REGEXP ? utf8 : NULL;
    }
    int mode=sp_str_encoding_mode_of(sp_rbval_string_bytes(r));
    return mode==SP_STR_BINARY ? ascii8bit : mode<SP_STR_FOREIGN ? utf8 : &encodings[mode-SP_STR_FOREIGN];
}
int rb_enc_get_index(VALUE value) { return rb_enc_to_index(rb_enc_get(value)); }
int sp_cext_enc_asciicompat(rb_encoding *encoding) { return sp_enc_ascii_compat(encoding->name); }
VALUE rb_enc_from_encoding(rb_encoding *encoding) {
    if(!encoding)return Qnil;
    sp_RbVal v={SP_TAG_ENCODING,0,{.s=encoding->name}};
    return sp_cext_value(v);
}
static rb_encoding *encoding_of(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    const char *name=r.tag==SP_TAG_ENCODING ? r.v.s : sp_rbval_string_bytes(r);
    if(name) {
        int index=rb_enc_find_index(name);
        if(index>=0)return rb_enc_from_index(index);
    }
    rb_raise(rb_eArgError,"unknown encoding name - %s",name ? name : "");
}
static VALUE string_like(const char *bytes,long len,int mode);
/* v in the encoding `to`, read as one of `from`, as String#encode converts it */
VALUE sp_cext_str_encode(VALUE v,rb_encoding *from,rb_encoding *to) {
    const char *bytes=string_bytes(v);
    int mode=sp_encoding_mode_of_name(to->name);
    if(from==to || (sp_str_ascii_only(bytes) && sp_enc_ascii_compat(from->name) && sp_enc_ascii_compat(to->name)))
        return string_like(bytes,RSTRING_LEN(v),mode);
    sp_RbVal target={SP_TAG_ENCODING,0,{.s=to->name}},source={SP_TAG_ENCODING,0,{.s=from->name}},none=sp_box_nil();
    const char *out=sp_str_encode(bytes,2,target,source,none,none,none);
    SP_GC_ROOT_STR(out);
    return string_like(out,(long)sp_str_byte_len(out),mode);
}
VALUE rb_str_encode(VALUE value,VALUE to,int flags,VALUE options) {
    if(flags || !NIL_P(options))rb_raise(rb_eNotImpError,"rb_str_encode with options is not supported");
    return sp_cext_str_encode(value,rb_enc_get(value),encoding_of(to));
}
static sp_String *string(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    if(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_STRBUF)return r.v.p;
    rb_raise(rb_eTypeError,"expected a shared String");
}
VALUE rb_str_freeze(VALUE v) {
    sp_String_freeze(string(v));return v;
}
VALUE rb_utf8_str_new(const char *bytes,long length) {
    return cext_str_new(bytes,length,0);
}
VALUE rb_enc_associate(VALUE value,rb_encoding *encoding) {
    sp_String_force_encoding(string(value),sp_encoding_mode_of_name(encoding->name));
    return value;
}
VALUE rb_enc_associate_index(VALUE value,int index) {
    rb_encoding *encoding=rb_enc_from_index(index);
    if(!encoding)rb_raise(rb_eArgError,"unknown encoding index %d",index);
    return rb_enc_associate(value,encoding);
}
VALUE rb_utf8_str_new_cstr(const char *bytes) { return rb_utf8_str_new(bytes,cstr_len(bytes)); }
/* the mode (SP_STR_*) of a new String of these bytes in this encoding (NULL is binary); raises for one it cannot hold */
static int new_str_mode(const char *bytes,long length,rb_encoding *encoding) {
    /* not answered as UTF-8: a String carries no US-ASCII mark, and these bytes would then decode */
    if(encoding==usascii && bytes)
        for(long i=0;i<length;i++)
            if((unsigned char)bytes[i]>=0x80)rb_raise(rb_eArgError,"a US-ASCII String of non-ASCII bytes is not supported");
    if(length<0)rb_raise(rb_eArgError,"negative string size");
    return !encoding || encoding==ascii8bit ? SP_STR_BINARY : encoding==usascii ? SP_STR_UTF8 : sp_encoding_mode_of_name(encoding->name);
}
/* In an interpreter text in UTF-16 or ISO-8859-1 becomes the same text in
 * UTF-8, which an encode to UTF-8 afterwards leaves as it is. A lone
 * surrogate becomes U+FFFD. */
static size_t utf8_put(char *out,unsigned int cp) {
    if(cp<0x80) { out[0]=(char)cp;return 1; }
    if(cp<0x800) { out[0]=(char)(0xc0|(cp>>6));out[1]=(char)(0x80|(cp&0x3f));return 2; }
    if(cp<0x10000) { out[0]=(char)(0xe0|(cp>>12));out[1]=(char)(0x80|((cp>>6)&0x3f));out[2]=(char)(0x80|(cp&0x3f));return 3; }
    out[0]=(char)(0xf0|(cp>>18));out[1]=(char)(0x80|((cp>>12)&0x3f));out[2]=(char)(0x80|((cp>>6)&0x3f));out[3]=(char)(0x80|(cp&0x3f));
    return 4;
}
static VALUE str_new_transcoded(const char *bytes,long length,rb_encoding *encoding) {
    const unsigned char *in=(const unsigned char *)bytes;
    char *out=malloc((size_t)length*3+4);
    if(!out)rb_raise(rb_eNoMemError,"failed to allocate memory");
    size_t n=0;
    if(encoding==latin1) {
        for(long i=0;i<length;i++)n+=utf8_put(out+n,in[i]);
    } else {
        int be=encoding==utf16be;
        for(long i=0;i+1<length;i+=2) {
            unsigned int u=be ? (unsigned)(in[i]<<8|in[i+1]) : (unsigned)(in[i+1]<<8|in[i]);
            if(u>=0xd800 && u<0xdc00 && i+3<length) {
                unsigned int lo=be ? (unsigned)(in[i+2]<<8|in[i+3]) : (unsigned)(in[i+3]<<8|in[i+2]);
                if(lo>=0xdc00 && lo<0xe000) { u=0x10000+((u-0xd800)<<10)+(lo-0xdc00);i+=2; }
                else u=0xfffd;
            } else if(u>=0xd800 && u<0xe000)u=0xfffd;
            n+=utf8_put(out+n,u);
        }
    }
    VALUE v=rb_utf8_str_new(out,(long)n);
    free(out);
    return v;
}
VALUE rb_enc_str_new(const char *bytes,long length,rb_encoding *encoding) {
    if(sp_cext_live && (encoding==latin1 || encoding==utf16le || encoding==utf16be))return str_new_transcoded(bytes,length,encoding);
    return string_like(bytes,length,new_str_mode(bytes,length,encoding));
}
const char *rb_enc_name(rb_encoding *encoding) { return encoding->name; }
int rb_enc_mbmaxlen(rb_encoding *encoding) {
    static const struct { const char *name;int length; } longer[]={
        {"UTF-16BE",4},{"UTF-16LE",4},{"UTF-32BE",4},{"UTF-32LE",4},{"UTF8",4},{"UTF-8",4},{"CESU-8",6},{"Emacs-Mule",4},
        {"EUC-TW",4},{"GB18030",4},{"stateless-",4},{"EUC-JP",3},{"eucJP-ms",3},{"CP51932",3},{"EUC-JIS-2004",3},
        {"EUC-KR",2},{"Windows-31J",2},{"Shift_JIS",2},{"SJIS",2},{"MacJapanese",2},{"Big5",2},{"CP949",2},{"CP950",2},
        {"CP951",2},{"GBK",2},{"GB2312",2},{"GB12345",2}};
    for(size_t i=0;i<sizeof longer/sizeof *longer;i++)
        if(!strncmp(encoding->name,longer[i].name,strlen(longer[i].name)))return longer[i].length;
    return 1;
}
static unsigned int utf8_codepoint(const unsigned char *p,const unsigned char *e,int *length) {
    unsigned int c=p[0];
    int n=c<0x80 ? 1 : (c&0xe0)==0xc0 ? 2 : (c&0xf0)==0xe0 ? 3 : (c&0xf8)==0xf0 ? 4 : 0;
    if(!n || e-p<n)return 0xffffffffu;
    if(n==1) { *length=1;return c; }
    unsigned int cp=c&(0x7fu>>n);
    for(int i=1;i<n;i++) { if((p[i]&0xc0)!=0x80)return 0xffffffffu; cp=(cp<<6)|(p[i]&0x3fu); }
    static const unsigned int least[]={0,0,0x80,0x800,0x10000};
    if(cp<least[n] || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff))return 0xffffffffu;
    *length=n;return cp;
}
/* the same for the encodings past those: a Unicode one's character, the bytes of any other's as a number */
static unsigned int wide_codepoint(const unsigned char *p,size_t size,int *length,rb_encoding *encoding) {
    sp_enc_rd reader;
    sp_tc_state state={0},from={0};
    if(!sp_enc_reader(encoding->name,&reader))rb_raise(rb_eNotImpError,"%s codepoints are not supported",encoding->name);
    int n=sp_enc_char_len(&reader,&state,p,size);
    if(n<=0)return 0xffffffffu;
    uint32_t cp=0;
    if(reader.unicode) {
        int el,ag;
        if(reader.e.dec(&reader.e,&from,p,size,&cp,&el,&ag)<=0 || cp==SP_TC_NONE)return 0xffffffffu;
    } else for(int i=0;i<n;i++)cp=cp<<8|p[i];
    *length=n;return cp;
}
unsigned int rb_enc_codepoint_len(const char *p,const char *e,int *length,rb_encoding *encoding) {
    if(e<=p)rb_raise(rb_eArgError,"empty string");
    const unsigned char *u=(const unsigned char *)p;
    unsigned int cp;
    int n=1;
    if(encoding==utf8)cp=utf8_codepoint(u,(const unsigned char *)e,&n);
    else if(encoding==usascii)cp=u[0]<0x80 ? u[0] : 0xffffffffu;
    else if(rb_enc_mbmaxlen(encoding)==1)cp=u[0];
    else cp=wide_codepoint(u,(size_t)(e-p),&n,encoding);
    if(cp==0xffffffffu)rb_raise(rb_eArgError,"invalid byte sequence in %s",encoding->name);
    if(length)*length=n;
    return cp;
}
int rb_enc_mbcput(unsigned int c,void *to,rb_encoding *encoding) {
    unsigned char *p=to;
    if(encoding!=utf8 || c<0x80) {
        if(c>(encoding==ascii8bit ? 0xffu : 0x7fu))rb_raise(rb_eArgError,"invalid codepoint 0x%x in %s",c,encoding->name);
        p[0]=(unsigned char)c;return 1;
    }
    if(c>0x10ffff || (c>=0xd800 && c<=0xdfff))rb_raise(rb_eArgError,"invalid codepoint 0x%x in UTF-8",c);
    const int n=c<0x800 ? 2 : c<0x10000 ? 3 : 4;
    for(int i=n-1;i>0;i--) { p[i]=(unsigned char)(0x80|(c&0x3f));c>>=6; }
    p[0]=(unsigned char)((0xf00u>>n)|c);return n;
}
/* (a byte that starts no character counts as one, as in CRuby) */
long rb_enc_strlen(const char *p,const char *e,rb_encoding *encoding) {
    if(encoding==utf16le || encoding==utf16be)rb_raise(rb_eNotImpError,"rb_enc_strlen of %s is not supported",encoding->name);
    if(encoding!=utf8)return e>p ? (long)(e-p) : 0;
    long count=0;
    for(const unsigned char *u=(const unsigned char *)p,*end=(const unsigned char *)e;u<end;count++) {
        int n=1;
        if(utf8_codepoint(u,end,&n)==0xffffffffu)n=1;
        u+=n;
    }
    return count;
}
VALUE rb_str_new_frozen(VALUE value) {
    if(rb_type(value)!=T_STRING)rb_raise(rb_eTypeError,"expected a String");
    sp_RbVal r=sp_cext_rbval(value);
    if(!(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_STRBUF) || sp_String_is_frozen(r.v.p))return value;
    sp_String *src=r.v.p;
    return rb_str_freeze(string_like(src->data,(long)src->len,sp_str_encoding_mode_of(src->data)));
}
VALUE rb_enc_interned_str(const char *bytes,long len,rb_encoding *encoding) {
    return rb_str_freeze(string_like(bytes,len,new_str_mode(bytes,len,encoding)));
}
VALUE rb_enc_interned_str_cstr(const char *bytes,rb_encoding *encoding) {
    return rb_enc_interned_str(bytes,cstr_len(bytes),encoding);
}
extern sp_bool sp_str_valid_encoding(const char *);
int sp_cext_enc_coderange(VALUE value) {
    return sp_str_is_ascii7(RSTRING_PTR(value)) ? ENC_CODERANGE_7BIT : ENC_CODERANGE_UNKNOWN;
}
int rb_enc_str_coderange(VALUE value) {
    const char *bytes=RSTRING_PTR(value);
    if(sp_str_ascii_only(bytes))return ENC_CODERANGE_7BIT;
    return sp_str_valid_encoding(bytes) ? ENC_CODERANGE_VALID : ENC_CODERANGE_BROKEN;
}
char *sp_cext_string_cstr(VALUE value) {
    char *bytes=RSTRING_PTR(value);
    if(memchr(bytes,0,(size_t)RSTRING_LEN(value)))rb_raise(rb_eArgError,"string contains null byte");
    return bytes;
}
char *sp_cext_string_ptr(VALUE v) {
    sp_RbVal r=sp_cext_rbval(v);
    if(sp_rbval_is_string(r))return (char *)sp_rbval_string_bytes(r);
    return string(v)->data;
}
long sp_cext_string_len(VALUE v) {
    sp_RbVal r=sp_cext_rbval(v);
    if(sp_rbval_is_string(r))return (long)sp_str_byte_len(sp_rbval_string_bytes(r));
    return (long)string(v)->len;
}
static sp_String *writable_string(VALUE v) {
    sp_String *s=string(v);
    if(sp_String_is_immutable(s))sp_raise_frozen_str(s->data);
    return s;
}
static void string_room(sp_String *s,long len) {
    if(len>INT64_MAX/2-64)rb_raise(rb_eArgError,"string size too big");
    if(!sp_fd_grow(s,len))rb_raise(rb_eNoMemError,"string allocation failed");
}
/* bytes of no encoding: the String keeps its own, whatever they are */
VALUE rb_str_cat(VALUE v,const char *s,long len) {
    if(len<0)rb_raise(rb_eArgError,"negative string size (or size too big)");
    sp_String *to=writable_string(v);
    if(len==0)return v;
    int ascii=(to->len==0||sp_fd_is_ascii7(to))&&len<=64&&sp_bytes_all_ascii7_small(s,(size_t)len);
    sp_fd_append_len(to,s,len);
    if(ascii)sp_fd_mark_ascii7(to);
    return v;
}
VALUE rb_str_cat_cstr(VALUE v,const char *s) { return rb_str_cat(v,s,cstr_len(s)); }
/* the bytes past the old length are zero, where CRuby leaves them unset */
VALUE rb_str_resize(VALUE v,long len) {
    if(len<0)rb_raise(rb_eArgError,"negative string size (or size too big)");
    sp_String *s=writable_string(v);
    if(len>s->len) { string_room(s,len);memset(s->data+s->len,0,(size_t)(len-s->len)); }
    s->len=len;s->data[len]=0;
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
    return v;
}
void rb_str_modify(VALUE v) {
    sp_String *s=writable_string(v);
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
}
void rb_str_modify_expand(VALUE v,long expand) {
    if(expand<0)rb_raise(rb_eArgError,"negative expanding string size");
    sp_String *s=writable_string(v);
    if(expand>INT64_MAX/2-64-s->len)rb_raise(rb_eArgError,"string size too big");
    string_room(s,s->len+expand);
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
}
void rb_str_set_len(VALUE v,long len) {
    sp_String *s=writable_string(v);
    if(len<0||len>s->cap)rb_raise(rb_eArgError,"probable buffer overflow: %ld for %ld",len,(long)s->cap);
    s->len=len;s->data[len]=0;
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
}
/* (binary, of this length from the start) */
VALUE rb_str_tmp_new(long length) { return rb_str_new(NULL,length); }
VALUE rb_str_buf_new(long capacity) {
    if(capacity<0)rb_raise(rb_eArgError,"negative string size (or size too big)");
    return sp_cext_value(sp_box_obj(cext_str_alloc(NULL,0,capacity,1),SP_BUILTIN_STRBUF));
}
extern const char *sp_str_sub_range(const char *,sp_int,sp_int);
/* a new shared String of these bytes in the encoding of a mode (SP_STR_*) */
static VALUE string_like(const char *bytes,long len,int mode) {
    sp_String *copy=cext_str_alloc(bytes,len,len,mode==SP_STR_BINARY);
    if(mode!=SP_STR_BINARY && mode!=SP_STR_UTF8)sp_String_force_encoding(copy,mode);
    return sp_cext_value(sp_box_obj(copy,SP_BUILTIN_STRBUF));
}
VALUE rb_str_substr(VALUE v,long beg,long len) {
    const char *bytes=RSTRING_PTR(v);
    const char *part=sp_str_sub_range(bytes,beg,len);
    if(!part)return Qnil;
    return string_like(part,(long)sp_str_byte_len(part),sp_str_encoding_mode_of(bytes));
}
VALUE rb_str_dup(VALUE v) {
    const char *bytes=RSTRING_PTR(v);
    return string_like(bytes,RSTRING_LEN(v),sp_str_encoding_mode_of(bytes));
}
VALUE rb_str_replace(VALUE v,VALUE from) {
    sp_String *s=writable_string(v);
    const char *bytes=RSTRING_PTR(from);
    long len=RSTRING_LEN(from);
    if(bytes==s->data)return v;
    int mode=sp_str_encoding_mode_of(bytes);
    if(len>s->len)string_room(s,len);
    memcpy(s->data,bytes,(size_t)len);
    s->len=len;s->data[len]=0;
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
    sp_String_force_encoding(s,mode);
    return v;
}
/* the Array a VALUE names, or NULL and its box in *typed: one with elements of one kind (sp_cext_ary_len and the others,
 * lib/sp_poly_cold.c), or no Array, which they refuse */
static inline sp_PolyArray *array(VALUE value,sp_RbVal *typed) {
    sp_RbVal r=sp_cext_rbval_fast(value);
    if(SP_LIKELY(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_POLY_ARRAY))return r.v.p;
    *typed=r;
    return NULL;
}
/* An interpreter has Arrays of the runtime with typed elements too
 * ($LOADED_FEATURES): the Array answers for them by its methods. */
static int array_by_call(VALUE value) {
    if(!sp_cext_live || SPECIAL_CONST_P(value))return 0;
    sp_RbVal r=sp_cext_rbval(value);
    return !(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_POLY_ARRAY);
}
VALUE rb_ary_new(void) { return sp_cext_value(sp_box_poly_array(sp_PolyArray_new())); }
VALUE rb_hash_new(void) { return sp_cext_value(sp_cext_hash_new()); }
VALUE rb_hash_new_capa(long capacity) {
    if(capacity<0)rb_raise(rb_eArgError,"negative hash size");
    return rb_hash_new();
}
/* A key's hash and eql? may read an Array, or be Ruby code. */
static inline sp_RbVal hash_key(VALUE key) {
    sp_RbVal k=sp_cext_rbval(key);
    if(SP_UNLIKELY(sp_cext_views!=NULL) && k.tag==SP_TAG_OBJ && k.cls_id!=SP_BUILTIN_STRBUF)sp_cext_views_turn();
    return k;
}
VALUE rb_hash_aset(VALUE hash,VALUE key,VALUE value) {
    sp_RbVal k=hash_key(key);
    sp_cext_hash_set(sp_cext_rbval(hash),k,sp_cext_rbval(value));
    return value;
}
size_t sp_cext_hash_size(VALUE hash) { return (size_t)sp_cext_hash_len(sp_cext_rbval(hash)); }
VALUE rb_hash_lookup2(VALUE hash,VALUE key,VALUE fallback) {
    sp_RbVal value,k=hash_key(key);
    return sp_cext_hash_find(sp_cext_rbval(hash),k,&value) ? sp_cext_value(value) : fallback;
}
VALUE rb_hash_lookup(VALUE hash,VALUE key) { return rb_hash_lookup2(hash,key,Qnil); }
VALUE rb_hash_dup(VALUE hash) {
    return sp_cext_value(sp_cext_hash_copy(sp_cext_rbval(hash)));
}
VALUE rb_hash_clear(VALUE hash) { sp_cext_hash_empty(sp_cext_rbval(hash)); return hash; }
VALUE rb_hash_freeze(VALUE hash) { return rb_obj_freeze(hash); }
/* A walk as Hash#each's: the callback may delete keys, any of them, and a new one raises where it is added. */
void rb_hash_foreach(VALUE hash,int (*each)(VALUE,VALUE,VALUE),VALUE arg) {
    (void)sp_cext_hash_len(sp_cext_rbval(hash));   /* (a Hash?) */
    int SP_CLEANUP(sp_hash_iter_leave) mark=sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER,sp_cext_rbval(hash).v.p,NULL);
    sp_RbVal key,value;
    while(sp_cext_hash_step(sp_cext_rbval(hash),mark,&key,&value)) {
        VALUE k=sp_cext_value(key);
        VALUE v=sp_cext_value(value);
        int answer=each(k,v,arg);
        if(answer==ST_STOP)break;
        if(answer==ST_DELETE)sp_cext_hash_drop(sp_cext_rbval(hash),sp_cext_rbval(k));
    }
}
VALUE rb_ary_new_capa(long capacity) {
    if(capacity<0)rb_raise(rb_eArgError,"negative array size");
    /* Capacity is a reservation hint; clamp huge hints safely while honoring normal pre-sizing. */
    if(capacity>(1L<<20))capacity=(1L<<20);
    return sp_cext_value(sp_box_poly_array(capacity>0?sp_PolyArray_new_cap((sp_int)capacity):sp_PolyArray_new()));
}
VALUE rb_ary_push(VALUE v,VALUE item) {
    if(array_by_call(v)){ rb_funcall(v,rb_intern("push"),1,item);return v; }
    sp_RbVal typed,value=sp_cext_rbval(item);
    sp_PolyArray *a=array(v,&typed);
    if(a)sp_PolyArray_push(a,value);
    else sp_cext_ary_push(typed,value);
    return v;
}
VALUE rb_ary_new_from_values(long n,const VALUE *values) {
    if(n<0)rb_raise(rb_eArgError,"negative array size");
    if((uintmax_t)n>SIZE_MAX/sizeof(sp_RbVal))rb_raise(rb_eArgError,"array size too big");
    sp_PolyArray *a=n?sp_PolyArray_new_cap((sp_int)n):sp_PolyArray_new();
    for(long i=0;i<n;i++)a->data[i]=sp_cext_rbval(values[i]);
    a->len=(sp_int)n;
    return sp_cext_value(sp_box_poly_array(a));
}
VALUE rb_ary_new_from_args(long n,...) {
    if(n<0)rb_raise(rb_eArgError,"negative array size");
    if((uintmax_t)n>SIZE_MAX/sizeof(sp_RbVal))rb_raise(rb_eArgError,"array size too big");
    sp_PolyArray *a=n?sp_PolyArray_new_cap((sp_int)n):sp_PolyArray_new();
    va_list ap;va_start(ap,n);
    for(long i=0;i<n;i++)a->data[i]=sp_cext_rbval(va_arg(ap,VALUE));
    va_end(ap);
    a->len=(sp_int)n;
    return sp_cext_value(sp_box_poly_array(a));
}
VALUE rb_ary_pop(VALUE v) {
    if(array_by_call(v))return rb_funcall(v,rb_intern("pop"),0);
    sp_cext_views_sync();
    sp_RbVal typed;
    sp_PolyArray *a=array(v,&typed);
    if(!a)return sp_cext_value(sp_cext_ary_pop(typed));
    if(a->frozen)sp_raise_frozen_array_at(a,SP_BUILTIN_POLY_ARRAY);
    return a->len ? sp_cext_value(a->data[--a->len]) : Qnil;
}
void rb_ary_store(VALUE v,long index,VALUE item) {
    if(array_by_call(v)){ rb_funcall(v,rb_intern("[]="),2,LONG2NUM(index),item);return; }
    sp_RbVal typed,value=sp_cext_rbval(item);
    sp_PolyArray *a=array(v,&typed);
    if(a && a->frozen)sp_raise_frozen_array_at(a,SP_BUILTIN_POLY_ARRAY);
    if(index<0) {
        const long len=a?(long)a->len:(long)sp_cext_ary_len(typed);
        index+=len;
        if(index<0)sp_raise_cls("IndexError",sp_sprintf("index %ld too small for array; minimum: %ld",index-len,-len));
    }
    if(!a)sp_cext_ary_set(typed,(sp_int)index,value);
    else {
        while(a->len<index)sp_PolyArray_push(a,sp_box_nil());
        if(index==a->len)sp_PolyArray_push(a,value);
        else { sp_gc_wb(a);a->data[index]=value; }
    }
    if(SP_UNLIKELY(sp_cext_views!=NULL))sp_cext_view_stored(v,index,item);
}
/* A new Array of the elements from begin, as CRuby's rb_ary_subseq: nil when
 * begin is past the end or either bound is negative. */
VALUE rb_ary_subseq(VALUE v,long begin,long length) {
    if(array_by_call(v))return rb_funcall(v,rb_intern("[]"),2,LONG2NUM(begin),LONG2NUM(length));
    sp_cext_views_sync();
    sp_RbVal typed=sp_box_nil();
    sp_PolyArray *a=array(v,&typed);
    const long len=a?(long)a->len:(long)sp_cext_ary_len(typed);
    if(begin>len || begin<0 || length<0)return Qnil;
    if(length>len-begin)length=len-begin;
    SP_GC_ROOT(a);SP_GC_ROOT_RBVAL(typed);
    sp_PolyArray *slice=length?sp_PolyArray_new_cap((sp_int)length):sp_PolyArray_new();
    SP_GC_ROOT(slice);
    if(a && length)memcpy(slice->data,a->data+begin,(size_t)length*sizeof(sp_RbVal));
    else for(long i=0;i<length;i++)sp_PolyArray_push(slice,sp_cext_ary_get(typed,(sp_int)(begin+i)));
    slice->len=(sp_int)length;
    return sp_cext_value(sp_box_poly_array(slice));
}
VALUE rb_hash_aref(VALUE hash,VALUE key) {
    sp_RbVal value,k=hash_key(key);
    if(SP_UNLIKELY(sp_cext_views!=NULL)) {
        if(sp_cext_hash_find(sp_cext_rbval(hash),k,&value))return sp_cext_value(value);
        sp_cext_views_turn();   /* (the default proc) */
    }
    return sp_cext_value(sp_cext_hash_get(sp_cext_rbval(hash),k));
}
VALUE rb_ary_entry(VALUE v,long i) {
    if(array_by_call(v))return rb_funcall(v,rb_intern("[]"),1,LONG2NUM(i));
    if(SP_UNLIKELY(sp_cext_views!=NULL))sp_cext_view_read(v,i<0?i+sp_cext_array_len(v):i);
    sp_RbVal typed;
    sp_PolyArray *a=array(v,&typed);
    if(!a)return sp_cext_value(sp_cext_ary_get(typed,(sp_int)i));
    if(i<0)i+=a->len;
    return i<0||i>=a->len?Qnil:sp_cext_value(a->data[i]);
}
long sp_cext_array_len(VALUE v) {
    if(array_by_call(v))return NUM2LONG(rb_funcall(v,rb_intern("length"),0));
    sp_RbVal typed;
    sp_PolyArray *a=array(v,&typed);
    return a?(long)a->len:(long)sp_cext_ary_len(typed);
}
ID rb_intern(const char *name) {
    if(!sp_json_sym_intern_fn)sp_raise_cls("RuntimeError","C extension symbol hook is missing");
    return (ID)sp_json_sym_intern_fn(name);
}
static const char *id_name(ID id) { return sp_sym_name_fn?sp_sym_name_fn((sp_sym)id):NULL; }
/* (NULL for what is no ID, as CRuby has it: its printf writes "(null)" for one) */
const char *rb_id2name(ID id) { const char *name = id_name(id);return name==sp_str_empty?NULL:name; }
/* GC.start: with threads the others are stopped first, their roots published */
void rb_gc_start(void) { sp_gc_collect_request(); }
int rb_block_given_p(void) { return current_block!=NULL; }
VALUE rb_block_proc(void) {
    if(!current_block)rb_raise(rb_eArgError,"tried to create Proc object without a block");
    return sp_cext_value(sp_box_obj(current_block,SP_BUILTIN_PROC));
}
VALUE rb_yield_values2(int argc,const VALUE *argv) {
    if(!current_block)sp_raise_cls("LocalJumpError","no block given");
    if(sp_cext_live) {
        if(argc<0)rb_raise(rb_eArgError,"negative block argument count");
        SP_GC_SAVE();
        sp_PolyArray *values=sp_PolyArray_new_cap((sp_int)argc);SP_GC_ROOT(values);
        for(int i=0;i<argc;i++)sp_PolyArray_push(values,sp_cext_rbval(argv[i]));
        return sp_cext_value(sp_cext_live->yield(current_block,argc,values->data));
    }
    if(argc<0 || argc>SP_PROC_ARG_SLOTS)rb_raise(rb_eArgError,"too many block arguments");
    sp_int raw[SP_PROC_ARG_SLOTS];
    for(int i=0;i<argc;i++) {
        sp_RbVal v=sp_cext_rbval_fast(argv[i]);_sp_proc_poly_args[i]=v;
        raw[i]=v.v.i;
    }
    if(argc && _sp_proc_poly_args[argc-1].tag==SP_TAG_OBJ && _sp_proc_poly_args[argc-1].cls_id<0)
        sp_cext_yield_last(current_block,_sp_proc_poly_args[argc-1].cls_id);
    return answer(call_ruby_unlocked(0,NULL,sp_box_nil(),argc,NULL,current_block,raw));
}
VALUE rb_yield(VALUE v) { return rb_yield_values2(1,&v); }
VALUE rb_yield_values(int argc,...) {
    if(argc<0 || argc>SP_PROC_ARG_SLOTS)rb_raise(rb_eArgError,"too many block arguments");
    VALUE values[SP_PROC_ARG_SLOTS];va_list args;va_start(args,argc);
    for(int i=0;i<argc;i++)values[i]=va_arg(args,VALUE);va_end(args);
    return rb_yield_values2(argc,values);
}
/* sp_cext_invoke is defined below with sp_cext_init and sp_cext_allocate. */
#endif

#ifdef SP_CEXT
sp_RbVal (*sp_cext_dispatch_fn)(int, const char *, sp_RbVal, int, const sp_RbVal *, sp_Proc *);
typedef struct { sp_gc_frame_hdr h; sp_RbVal v[8]; } CextDispatchFrame;
enum { _sp_cext_dispatch_frame_ok = 1 / (offsetof(CextDispatchFrame, v) == sizeof(sp_gc_frame_hdr)) };
static VALUE dispatch(int kind, const char *key, VALUE receiver, int argc, const VALUE *args, sp_Proc *block) {
    if (!key) rb_raise(rb_eArgError, "unknown C extension dispatch name");
    if (!sp_cext_dispatch_fn) rb_raise(rb_eRuntimeError, "C extension dispatch hook is missing");
    if (argc < 0) rb_raise(rb_eArgError, "negative C extension call arity");
    if (argc && !args) rb_raise(rb_eArgError, "missing C extension arguments");
    if (argc == 0) {
        SP_GC_ROOT(block);
        return answer(call_ruby_unlocked(kind, key, sp_cext_rbval_fast(receiver), 0, NULL, block, NULL));
    }
    if (argc <= 8) {
        SP_GC_SAVE();
        SP_GC_ROOT(block);
        CextDispatchFrame sargs;
        sargs.h.nv = argc;
        sargs.h.np = 0;
        for (int i = 0; i < argc; i++) sargs.v[i] = sp_cext_rbval_fast(args[i]);
        SP_GC_ROOT_FRAME(sargs);
        return answer(call_ruby_unlocked(kind, key, sp_cext_rbval_fast(receiver), argc, sargs.v, block, NULL));
    }
    SP_GC_ROOT(block);
    sp_PolyArray *boxed = sp_PolyArray_new_cap((sp_int)argc);
    SP_GC_ROOT(boxed);
    for (int i = 0; i < argc; i++) boxed->data[i] = sp_cext_rbval(args[i]);
    boxed->len = (sp_int)argc;
    return answer(call_ruby_unlocked(kind, key, sp_cext_rbval_fast(receiver), argc, boxed->data, block, NULL));
}
/* weak: Fluxpinel has its own (fluxpinel/src/cext_api.c) */
SP_WEAK VALUE rb_class_new_instance_kw(int argc, const VALUE *argv, VALUE klass, int kw) {
    return dispatch(kw && argc > 0 ? CEXT_SEND_KW : CEXT_SEND, "new", klass, argc, argv, NULL);
}
VALUE sp_cext_send(VALUE receiver, const char *name, int argc, const VALUE *args, sp_Proc *block) {
    return dispatch(CEXT_SEND, name, receiver, argc, args, block);
}
VALUE sp_cext_send_kw(VALUE receiver, const char *name, int argc, const VALUE *args) {
    return dispatch(CEXT_SEND_KW, name, receiver, argc, args, NULL);
}
VALUE sp_cext_code(const char *code, VALUE receiver, int argc, const VALUE *args) {
    return dispatch(CEXT_CODE, code, receiver, argc, args, NULL);
}
static inline int plain_class_p(VALUE v) {
#ifdef SP_CEXT_DIRECT
    return (v & 0xff) == SP_CEXT_CLASS_FLAG;
#else
    (void)v;
    return 0;
#endif
}
VALUE rb_funcallv(VALUE receiver, ID id, int argc, const VALUE *args) {
    const char *name = rb_id2name(id);
    if (!name) rb_raise(rb_eArgError, "unknown method ID");
    /* numo-narray sends Complex() to rb_intern("Kernel"), the ID for the module: an ID is a small number, which no object's
     * address is (a class can be, spinel_direct.h), and in CRuby an odd one, so an Integer */
    if (SP_UNLIKELY(receiver < 1 << 20 && !SPECIAL_CONST_P(receiver) && !plain_class_p(receiver))) receiver = INT2FIX((long)receiver);
    /* Class.new in Init: the class the recorder declared for it */
    if (binding && argc <= 1 && receiver == rb_cClass && !strcmp(name, "new"))
        return rb_class_new(argc ? args[0] : rb_cObject);
    return dispatch(CEXT_SEND, name, receiver, argc, args, NULL);
}
/* rb_apply: a send of the Array's elements */
VALUE rb_apply(VALUE receiver, ID id, VALUE list) {
    const long n = RARRAY_LEN(list);   /* or TypeError */
    if (n > INT_MAX) rb_raise(rb_eArgError, "too many arguments");
    return rb_funcallv(receiver, id, (int)n, sp_cext_array_const_ptr(list));
}
VALUE rb_funcall(VALUE receiver, ID id, int argc, ...) {
    if (argc < 0) rb_raise(rb_eArgError, "negative C extension call arity");
    VALUE sargs[16];
    VALUE *args = argc ? sargs : NULL;
    VALUE *heap_args = NULL;
    SP_GC_SAVE();
    if (SP_UNLIKELY(argc > 16)) {
        heap_args = sp_gc_alloc((size_t)argc * sizeof(VALUE), NULL, NULL);
        if (!heap_args) rb_raise(rb_eNoMemError, "C argument allocation failed");
        _sp_gc_root_push((void **)&heap_args);
        args = heap_args;
    }
    va_list ap; va_start(ap, argc);
    for (int i = 0; i < argc; i++) args[i] = va_arg(ap, VALUE);
    va_end(ap); return rb_funcallv(receiver, id, argc, args);
}
/* A name without the @ ("-instances") is a hidden ivar, which no Ruby code
   reads (sp_cext_hidden_set); the rest are the object's own, reached
   through the program's ivar stubs. */
static int hidden_ivar(const char *name) { return name && name[0] && name[0] != '@'; }
VALUE rb_iv_get(VALUE receiver, const char *name) {
    if (hidden_ivar(name)) return sp_cext_value(sp_cext_hidden_get(sp_cext_rbval(receiver), (sp_sym)rb_intern(name)));
    return dispatch(CEXT_IVAR_GET, name, receiver, 0, NULL, NULL);
}
VALUE rb_iv_set(VALUE receiver, const char *name, VALUE value) {
    if (hidden_ivar(name)) {
        sp_cext_hidden_set(sp_cext_rbval(receiver), (sp_sym)rb_intern(name), sp_cext_rbval(value));
        return value;
    }
    return dispatch(CEXT_IVAR_SET, name, receiver, 1, &value, NULL);
}
VALUE rb_ivar_get(VALUE receiver, ID id) { return rb_iv_get(receiver, id_name(id)); }
VALUE rb_ivar_set(VALUE receiver, ID id, VALUE value) { return rb_iv_set(receiver, id_name(id), value); }
VALUE rb_ivar_defined(VALUE receiver, ID id) {
    const char *name = id_name(id);
    if (!hidden_ivar(name) && sp_cext_live) return sp_cext_live->ivar_defined(sp_cext_rbval(receiver), name) ? Qtrue : Qfalse;
    if (!hidden_ivar(name)) return RTEST(dispatch(CEXT_IVAR_DEFINED, name, receiver, 0, NULL, NULL)) ? Qtrue : Qfalse;
    return sp_cext_hidden_defined(sp_cext_rbval(receiver), (sp_sym)id) ? Qtrue : Qfalse;
}
VALUE rb_const_get(VALUE receiver, ID id) {
    (void)class_name(receiver);
    /* Not dispatched for a constant this extension's Init defined: the recorder answers it from its binding, so no stub exists. */
    if (binding) {
        char *full = qualified(receiver, id_name(id)); long slot = -1;
        for (size_t i = init_path_count; i-- > 0 && slot < 0;) if (!strcmp(init_paths[i].path, full)) slot = init_paths[i].slot >= 0 && init_paths[i].owner == binding ? init_paths[i].slot : -2;
        free(full);
        if (slot >= 0) return binding->constants[slot];
    }
    return dispatch(CEXT_CONST_GET, id_name(id), receiver, 0, NULL, NULL);
}
VALUE rb_const_get_at(VALUE receiver, ID id) { return rb_const_get(receiver, id); }
static int const_defined(VALUE receiver, ID id, VALUE inherit) {
    const char *name = rb_id2name(id);
    const int known = sp_cext_live && !RTEST(inherit) ? -1 : sp_cext_const_defined_in_init(receiver, name);
    if (known >= 0) return known;
    if (sp_cext_live) return RTEST(rb_funcall(receiver, rb_intern("const_defined?"), 2, ID2SYM(id), inherit));
    (void)class_name(receiver);
    return RTEST(dispatch(CEXT_CONST_DEFINED, name, receiver, 1, &inherit, NULL));
}
int rb_const_defined(VALUE receiver, ID id) { return const_defined(receiver, id, Qtrue); }
int rb_const_defined_at(VALUE receiver, ID id) { return const_defined(receiver, id, Qfalse); }
VALUE rb_eval_string(const char *code) { return dispatch(CEXT_EVAL, code, Qnil, 0, NULL, NULL); }
ID rb_intern2(const char *s, long len) {
    if (len < 0) rb_raise(rb_eArgError, "negative symbol length");
    if (len > 0 && !s) rb_raise(rb_eArgError, "missing symbol name");
    if (!sp_sym_intern_n_fn) sp_raise_cls("RuntimeError", "C extension symbol hook is missing");
    return (ID)sp_sym_intern_n_fn(len ? s : "", (size_t)len);
}
#endif

#ifdef SP_CEXT
extern SP_TLS int _sp_proc_kwpos;
typedef struct {
    rb_block_call_func_t callback;
    VALUE data;       /* as C gave it: a VALUE, or a pointer of its own */
    int foreign;      /* the latter, a struct the callback fills */
    sp_RbVal held;    /* what data names when it is a handle, else nil */
    sp_Proc *outer;   /* the block, and the name where it is known, of the C method that made it */
    const char *method;
} CextCallback;
static void callback_scan(void *p) {
    sp_gc_mark(p);
    CextCallback *cap = p;
    sp_mark_rbval(cap->held);
    sp_cext_mark_maybe(cap->data);
    sp_gc_mark(cap->outer);
}
static sp_int callback_trampoline(void *p, sp_int argc, sp_int *raw) {
    (void)raw;
    const int entry_roots = sp_gc_nroots;
    CextCallback *cap = p;
    SP_GC_ROOT(cap);
    _sp_proc_kwpos = 0;   /* C gets the keywords as a Hash either way */
    sp_cext_lock();
    sp_cext_arena_mark mark = sp_cext_arena_enter();
    void *saved = sp_cext_current_block;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm();
        sp_cext_current_block = saved;
        sp_cext_arena_restore(mark);
        sp_gc_nroots = entry_roots;
        sp_cext_unlock();
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    if (argc < 0 || argc > SP_PROC_ARG_SLOTS) rb_raise(rb_eArgError, "too many callback arguments");
    const sp_cext_named named = {cap->method, cap->outer};
    sp_cext_current_block = cap->method ? SP_CEXT_NAMED(&named) : cap->outer;
    VALUE argv[SP_PROC_ARG_SLOTS];
    for (int i = 0; i < argc; i++) argv[i] = sp_cext_value(sp_cext_widen_array(_sp_proc_poly_args[i]));
    VALUE yielded = argc ? argv[0] : Qnil;
    VALUE data = cap->held.tag == SP_TAG_NIL ? cap->data : sp_cext_value(cap->held);
    VALUE result = cap->callback(yielded, data, (int)argc, argv, Qnil);
    sp_cext_views_sync();
    sp_RbVal boxed = sp_cext_rbval(result);
    sp_exc_disarm();
    sp_cext_current_block = saved;
    /* a value the callback put in the struct is read after the iteration */
    if (cap->foreign && mark.depth) mark.handles = SP_CEXT_KEEP_PINS;
    sp_cext_arena_restore(mark);
    sp_cext_unlock();
    _sp_proc_poly_ret = boxed;
    return boxed.v.i;
}
sp_RbVal (*sp_cext_catch_fn)(sp_RbVal, sp_RbVal (*)(void *), void *);
void (*sp_cext_throw_fn)(sp_RbVal, sp_RbVal);
/* A C body run under a Ruby catch. What it took stays pinned when it returns
 * and when a throw or a raise leaves it: `data` may point to a struct the body
 * filled, which the caller reads next (rb_protect). */
extern SP_TLS sp_cext_arena_mark sp_catch_cextmark[];
#ifndef SP_TLS_GROUP
extern SP_TLS volatile int sp_catch_top;
#endif
typedef struct { rb_block_call_func_t fn; VALUE tag, data; } CatchBody;
static sp_RbVal catch_body(void *p) {
    CatchBody *body = p;
    sp_cext_arena_mark mark = sp_cext_arena_enter();
    mark.handles = SP_CEXT_KEEP_PINS;
    sp_catch_cextmark[sp_catch_top - 1].handles = SP_CEXT_KEEP_PINS;
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); sp_cext_arena_restore(mark); sp_gc_nroots = roots;
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    sp_exc_cextmark[sp_exc_top - 1].handles = SP_CEXT_KEEP_PINS;
    VALUE result = body->fn(body->tag, body->data, 0, NULL, Qnil);
    sp_cext_views_sync();
    sp_RbVal value = sp_cext_rbval(result);
    sp_exc_disarm(); sp_cext_arena_restore(mark);
    return value;
}
static sp_RbVal catch_under(sp_RbVal tag, sp_RbVal (*fn)(void *), void *p) {
    if (!sp_cext_catch_fn || !sp_cext_throw_fn) rb_raise(rb_eRuntimeError, "C extension catch hook is missing");
    return sp_cext_catch_fn(tag, fn, p);
}
VALUE rb_catch_obj(VALUE tag, rb_block_call_func_t fn, VALUE data) {
    CatchBody body = {fn, tag, data};
    return sp_cext_value(catch_under(sp_cext_rbval(tag), catch_body, &body));
}
VALUE rb_catch(const char *tag, rb_block_call_func_t fn, VALUE data) { return rb_catch_obj(ID2SYM(rb_intern(tag)), fn, data); }
void rb_throw_obj(VALUE tag, VALUE value) {
    if (!sp_cext_throw_fn) rb_raise(rb_eRuntimeError, "C extension catch hook is missing");
    sp_cext_throw_fn(sp_cext_rbval(tag), sp_cext_rbval(value));
    abort();
}
void rb_throw(const char *tag, VALUE value) { rb_throw_obj(ID2SYM(rb_intern(tag)), value); }
/* The Proc of a C callback and its data (rb_block_call, rb_proc_new). */
sp_Proc *sp_cext_callback_proc(rb_block_call_func_t fn, VALUE data) {
    CextCallback *cap = sp_gc_alloc(sizeof(*cap), NULL, callback_scan);
    SP_GC_ROOT(cap);
    const sp_cext_named *const call = sp_cext_named_call();
    cap->callback = fn; cap->outer = current_block; cap->method = call ? call->name : NULL;
    cap->data = data; cap->foreign = sp_cext_foreign_p(data);
    cap->held = sp_cext_handle_p(data) ? sp_cext_rbval(data) : sp_box_nil();
    return sp_proc_new_meta((void *)callback_trampoline, cap, callback_scan, -1, FALSE, 0, NULL, NULL);
}
/* rb_block_call runs its call under a catch whose tag is the block call
 * itself, so rb_iter_break leaves the iteration as a Ruby break does: the
 * ensures between run, and rb_block_call returns the break value. */
typedef struct IterCall {
    VALUE receiver; const char *name; int argc; const VALUE *argv; sp_Proc *block;
    sp_RbVal tag; struct IterCall *outer;
} IterCall;
static SP_TLS IterCall *iteration;
static sp_RbVal iterate(void *p) {
    IterCall *call = p;
    return sp_cext_rbval(dispatch(0, call->name, call->receiver, call->argc, call->argv, call->block));
}
VALUE rb_block_call(VALUE receiver, ID id, int argc, const VALUE *argv, rb_block_call_func_t fn, VALUE data) {
    if (!fn) return rb_funcallv(receiver, id, argc, argv);
    sp_Proc *block = sp_cext_callback_proc(fn, data);
    SP_GC_ROOT(block);
    sp_RbVal tag = sp_box_obj(block->cap, SP_BUILTIN_OBJECT);
    IterCall call = {receiver, id_name(id), argc, argv, block, tag, iteration};
    IterCall *volatile outer = iteration;
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); iteration = outer; sp_gc_nroots = roots;
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    iteration = &call;
    sp_RbVal result = catch_under(tag, iterate, &call);
    sp_exc_disarm(); iteration = outer;
    return sp_cext_value(result);
}
void rb_iter_break_value(VALUE value) {
    if (!iteration) sp_raise_cls("LocalJumpError", "break from proc-closure");
    sp_cext_throw_fn(iteration->tag, sp_cext_rbval(value));
    abort();
}
void rb_iter_break(void) { rb_iter_break_value(Qnil); }
#endif

#ifdef SP_CEXT
VALUE rb_str_intern(VALUE v) {
    sp_RbVal r = sp_cext_rbval(v);
    if (sp_rbval_is_string(r)) {
        const char *bytes = sp_rbval_string_bytes(r);
        return ID2SYM(rb_intern2(bytes, (long)sp_str_byte_len(bytes)));
    }
    sp_String *s = string(v);
    return ID2SYM(rb_intern2(s->data, (long)s->len));
}
/* SYM2ID in the retained objects, compiled for the recorder's scan */
ID sp_cext_scanned_sym2id(VALUE v) { return rb_sym2id(v); }
#endif

#ifdef SP_CEXT
void sp_cext_init(sp_cext_extension *extension) {
    sp_cext_lock();
    if (SP_LIKELY(extension->initialized)) { sp_cext_unlock(); return; }
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); sp_gc_nroots = roots; sp_cext_unlock();
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    sp_cext_init_locked(extension);
    sp_exc_disarm(); sp_cext_unlock();
    return;
}
#endif

#ifdef SP_CEXT
/* Neither entry arms a frame of its own: the handler a raise or an unwind
 * lands in puts the arena, the current block and the lock's depth back to its
 * checkpoint before the jump (sp_poly_recur_unwind), and restores its roots. */
void *sp_cext_allocate(sp_cext_extension *ext,int slot,int cls) {
    if (slot == CEXT_PLAIN_ALLOCATOR) return sp_cext_object_alloc_fn(cls);
    sp_cext_lock();
    sp_cext_arena_mark mark = sp_cext_arena_enter();
    /* rb_undef_alloc_func: no slot, as CRuby's allocator-undefined class */
    if (slot < 0) rb_raise(rb_eTypeError, "allocator undefined for %s", sp_obj_cls_name_fn ? sp_obj_cls_name_fn(cls) : "class");
    if (SP_UNLIKELY(!ext->initialized)) sp_cext_init_locked(ext);
    sp_RbVal k = {SP_TAG_CLASS, cls, {.i = cls}};
    VALUE obj = ((VALUE (*)(VALUE))ext->functions[slot])(sp_cext_value(k));
    sp_RbVal r = sp_cext_rbval(obj);
    if (r.tag != SP_TAG_OBJ || !r.v.p || r.cls_id != cls) rb_raise(rb_eTypeError, "allocator returned the wrong class");
    void *result = r.v.p;
    sp_cext_arena_restore(mark); sp_cext_unlock();
    return result;
}
#endif

#ifdef SP_CEXT
VALUE sp_cext_apply(VALUE (*fn)(ANYARGS), int arity, VALUE recv, int argc, VALUE *argv, VALUE list) {
    if (arity == -1) return ((VALUE (*)(int,VALUE *,VALUE))fn)(argc, argv, recv);
    if (arity == -2) return ((VALUE (*)(VALUE,VALUE))fn)(recv, list);
    switch (arity) {
    case 0: return ((VALUE (*)(VALUE))fn)(recv);
    case 1: return ((VALUE (*)(VALUE, VALUE))fn)(recv, argv[0]);
    case 2: return ((VALUE (*)(VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1]);
    case 3: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2]);
    case 4: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3]);
    case 5: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4]);
    case 6: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5]);
    case 7: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6]);
    case 8: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7]);
    case 9: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8]);
    case 10: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9]);
    case 11: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10]);
    case 12: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11]);
    case 13: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11], argv[12]);
    case 14: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11], argv[12], argv[13]);
    case 15: return ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11], argv[12], argv[13], argv[14]);
    default: rb_raise(rb_eArgError, "unsupported C method arity");
    }
}
void sp_cext_undefined(const sp_cext_extension *ext,int slot,sp_RbVal self,int argc,sp_RbVal *args) {
    const char *name="method";
    for(size_t i=0;i<ext->late_count;i++)if(ext->late[i].slot==slot)name=ext->late[i].name;
    sp_raise_nomethod(sp_nomethod_msg_args(name,self,argc,args));
}
sp_RbVal sp_cext_invoke_named(sp_cext_extension *ext,int slot,int arity,sp_RbVal self,sp_PolyArray *args,sp_Proc *block,const char *name) {
    const sp_cext_named named = {name, block};
    if (SP_UNLIKELY(!ext->functions[slot])) sp_cext_undefined(ext, slot, self, args ? (int)args->len : 0, args ? args->data : NULL);
    SP_GC_ROOT_RBVAL(self); SP_GC_ROOT(args); SP_GC_ROOT(block);
    const int body_roots = sp_gc_nroots;
    /* takes the lock, forgets a finished rescue's rb_errinfo() (sqlite3's
       step() re-raised the last one), opens the arena, sets the block */
    sp_cext_call call;
    sp_cext_call_enter(ext, &call, name ? SP_CEXT_NAMED(&named) : block);
    int argc = args ? (int)args->len : 0;
    if (arity >= 0 && argc != arity) {
        rb_raise(rb_eArgError, "wrong number of arguments (given %d, expected %d)", argc, arity);
    }
    VALUE sargv[16];
    VALUE *argv = NULL;
    VALUE *heap_argv = NULL;
    if (argc > 0 && arity != -2) {
        if (SP_UNLIKELY(argc > 16)) {
            heap_argv = sp_gc_alloc((size_t)argc * sizeof(VALUE), NULL, NULL);
            if (!heap_argv) rb_raise(rb_eNoMemError, "C argument allocation failed");
            _sp_gc_root_push((void **)&heap_argv);
            argv = heap_argv;
        } else {
            argv = sargv;
        }
        /* the rooted Array holds them, the caller holds the receiver */
        for (int i = 0; i < argc; i++) argv[i] = sp_cext_value_borrowed(args->data[i]);
    }
    VALUE recv = sp_cext_value_borrowed(self), result = Qnil;
    VALUE (*fn)(ANYARGS) = ext->functions[slot];
    result = sp_cext_apply(fn, arity, recv, argc, argv, arity == -2 ? sp_cext_value_borrowed(sp_box_poly_array(args)) : Qnil);
    sp_RbVal value = sp_cext_rbval_fast(result);
    sp_cext_call_leave(&call);
    sp_gc_nroots = body_roots;
    return value;
}
sp_RbVal sp_cext_invoke(sp_cext_extension *ext,int slot,int arity,sp_RbVal self,sp_PolyArray *args,sp_Proc *block) {
    return sp_cext_invoke_named(ext, slot, arity, self, args, block, NULL);
}
#endif
