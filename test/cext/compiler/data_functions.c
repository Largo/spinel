/* RDATA: the mark and free functions of one object, read and changed. */
#include <ruby.h>
#define BOOL(test) ((test) ? Qtrue : Qfalse)

typedef struct { int number; VALUE held; } Item;
static long freed, freed_other, marked;

static void item_mark(void *p) { marked++; rb_gc_mark(((Item *)p)->held); }
static void item_free(void *p) { freed++; xfree(p); }
static void other_free(void *p) { freed_other++; xfree(p); }

static Item *item(VALUE self) {
    Item *it;
    Data_Get_Struct(self, Item, it);
    return it;
}
static VALUE item_new(VALUE klass, VALUE number, VALUE held) {
    Item *it = ALLOC(Item);
    it->number = NUM2INT(number);
    it->held = held;
    return Data_Wrap_Struct(klass, item_mark, item_free, it);
}
static VALUE item_number(VALUE self) { return INT2NUM(((Item *)RDATA(self)->data)->number); }
static VALUE item_held(VALUE self) { return item(self)->held; }
static VALUE item_functions(VALUE self) {
    return rb_ary_new_from_args(4, BOOL(RDATA(self)->dmark == (RUBY_DATA_FUNC)item_mark), BOOL(RDATA(self)->dfree == (RUBY_DATA_FUNC)item_free),
                                BOOL(RDATA(self)->dfree == NULL), BOOL(RTYPEDDATA_P(self)));
}
static VALUE item_other(VALUE self) { RDATA(self)->dfree = other_free; return self; }
static VALUE item_keep(VALUE self) { RDATA(self)->dfree = NULL; return self; }
static VALUE item_own(VALUE self) { RDATA(self)->dfree = item_free; return self; }
static VALUE item_forget(VALUE self) { RDATA(self)->dmark = NULL; item(self)->held = Qnil; return self; }
/* the data pointer changes, and RDATA answers the new one */
static VALUE item_replace(VALUE self, VALUE number) {
    Item *old = item(self), *it = ALLOC(Item);
    it->number = NUM2INT(number);
    it->held = old->held;
    DATA_PTR(self) = it;
    xfree(old);
    return BOOL(RDATA(self)->data == it);
}
/* what is neither */
static const rb_data_type_t point_type = { "data/point", { NULL, RUBY_TYPED_DEFAULT_FREE, NULL, }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static const rb_data_type_t other_type = { "data/other", { NULL, RUBY_TYPED_DEFAULT_FREE, NULL, }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY };
static VALUE point_alloc(VALUE klass) { int *n; return TypedData_Make_Struct(klass, int, &point_type, n); }
static VALUE number_of(VALUE self, VALUE v) { (void)self; Check_Type(v, T_DATA); return INT2NUM(item(v)->number); }
static VALUE item_of(VALUE self, VALUE v) { Item *it; (void)self; Data_Get_Struct(v, Item, it); return INT2NUM(it->number); }
static VALUE point_of(VALUE self, VALUE v) { int *n; (void)self; TypedData_Get_Struct(v, int, &point_type, n); return INT2NUM(*n); }
static VALUE other_of(VALUE self, VALUE v) { int *n; (void)self; TypedData_Get_Struct(v, int, &other_type, n); return INT2NUM(*n); }
static VALUE counts(VALUE self) { (void)self; return rb_ary_new_from_args(3, LONG2NUM(freed), LONG2NUM(freed_other), BOOL(marked > 0)); }

void Init_data_functions(void) {
    VALUE c = rb_define_class("DataItem", rb_cObject);
    rb_undef_alloc_func(c);
    rb_define_singleton_method(c, "new", item_new, 2);
    rb_define_singleton_method(c, "counts", counts, 0);
    rb_define_method(c, "number", item_number, 0);
    rb_define_method(c, "held", item_held, 0);
    rb_define_method(c, "functions", item_functions, 0);
    rb_define_method(c, "other", item_other, 0);
    rb_define_method(c, "keep", item_keep, 0);
    rb_define_method(c, "own", item_own, 0);
    rb_define_method(c, "forget", item_forget, 0);
    rb_define_method(c, "replace", item_replace, 1);
    rb_define_singleton_method(c, "number_of", number_of, 1);
    rb_define_singleton_method(c, "item_of", item_of, 1);
    rb_define_singleton_method(c, "point_of", point_of, 1);
    rb_define_singleton_method(c, "other_of", other_of, 1);
    rb_define_alloc_func(rb_define_class("DataPoint", rb_cObject), point_alloc);
}
