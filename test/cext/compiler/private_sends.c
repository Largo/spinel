#include <ruby.h>

static VALUE secret(VALUE self, VALUE obj) { (void)self; return rb_funcall(obj, rb_intern("secret"), 0); }
static VALUE guarded(VALUE self, VALUE obj, VALUE n) { (void)self; return rb_funcall(obj, rb_intern("guarded"), 1, n); }
/* the calls that reach public methods alone, of a literal and of a computed name; rb_funcall3 is rb_funcallv_public */
static VALUE outside(VALUE self, VALUE obj, VALUE name, VALUE way) {
    (void)self;
    switch (NUM2INT(way)) {
    case 0: return rb_funcallv_public(obj, rb_to_id(name), 0, NULL);
    case 1: return rb_funcall3(obj, rb_intern("secret"), 0, NULL);
    case 2: return rb_funcall_with_block(obj, rb_intern("secret"), 0, NULL, Qnil);
    case 3: return rb_funcall_passing_block(obj, rb_intern("secret"), 0, NULL);
    default: return rb_funcallv_public(obj, rb_intern("guarded"), 1, &way);
    }
}
static VALUE open_one(VALUE self, VALUE obj) { (void)self; return rb_funcall(obj, rb_intern("open_one"), 0); }

void Init_private_sends(void) {
    VALUE mod = rb_define_module("PrivateSends");
    rb_define_module_function(mod, "secret", secret, 1);
    rb_define_module_function(mod, "guarded", guarded, 2);
    rb_define_module_function(mod, "open_one", open_one, 1);
    rb_define_module_function(mod, "outside", outside, 3);
}
