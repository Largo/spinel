/* commonmarker for Fluxpinel: the Ruby side.
 *
 * Defines what the gem's own Rust extension defines (the private
 * commonmark_* methods of Commonmarker and Commonmarker::Config), on the
 * C interface of the crate beside this file. The gem's Ruby files are
 * used as they are.
 *
 * Not here: Commonmarker::Node. Commonmarker.parse and the rendering of a
 * Node raise NotImplementedError. */

#include <ruby.h>
#include <stdint.h>
#include <string.h>

typedef struct fxcm_config fxcm_config;
typedef void (*fxcm_emit)(void *, const char *, const char *, int, const unsigned char *, size_t, int64_t);

fxcm_config *fxcm_new(void);
void fxcm_free(fxcm_config *);
void fxcm_text_free(unsigned char *, size_t);
void fxcm_defaults(fxcm_emit, void *);
int fxcm_set(fxcm_config *, const char *, const char *, int, const unsigned char *, size_t, int64_t,
             unsigned char **, size_t *);
int fxcm_highlighter(fxcm_config *, const unsigned char *, size_t, const unsigned char *, size_t,
                     unsigned char **, size_t *);
int fxcm_to_html(const fxcm_config *, const unsigned char *, size_t, unsigned char **, size_t *);
int fxcm_to_commonmark(const fxcm_config *, const unsigned char *, size_t, unsigned char **, size_t *);

enum { TAG_NIL, TAG_FALSE, TAG_TRUE, TAG_INTEGER, TAG_STRING, TAG_SYMBOL, TAG_OTHER };

static VALUE cCommonmarker;

typedef struct {
  fxcm_config *config;
} Instance;

static void instance_free(void *p) {
  Instance *in = (Instance *)p;
  if (in->config) fxcm_free(in->config);
  xfree(in);
}

static const rb_data_type_t instance_type = {
  "Commonmarker", { 0, instance_free, 0 }, 0, 0, RUBY_TYPED_FREE_IMMEDIATELY
};

static VALUE instance_alloc(VALUE klass) {
  Instance *in;
  VALUE obj = TypedData_Make_Struct(klass, Instance, &instance_type, in);
  in->config = NULL;
  return obj;
}

/* Raises the error the Rust side described: its first byte names the class. */
static void raise_text(unsigned char *text, size_t len) {
  VALUE klass = rb_eRuntimeError;
  VALUE msg;
  char kind = len ? (char)text[0] : 'R';
  if (kind == 'T') klass = rb_eTypeError;
  else if (kind == 'A') klass = rb_eArgError;
  else if (kind == 'E') klass = rb_eEncodingError;
  else if (kind == 'N') klass = rb_const_get(cCommonmarker, rb_intern("NestingDepthExceededError"));
  msg = rb_utf8_str_new(len ? (const char *)text + 1 : "", len ? (long)len - 1 : 0);
  fxcm_text_free(text, len);
  rb_exc_raise(rb_exc_new_str(klass, msg));
}

typedef struct {
  fxcm_config *config;
  const char *section;
  unsigned char *error;
  size_t error_len;
} SetCtx;

static int set_one(VALUE key, VALUE value, VALUE arg) {
  SetCtx *ctx = (SetCtx *)arg;
  int tag = TAG_OTHER;
  const char *text = "";
  size_t len = 0;
  int64_t number = 0;
  VALUE name;
  if (!SYMBOL_P(key)) return ST_CONTINUE;
  name = rb_sym2str(key);
  if (NIL_P(value)) tag = TAG_NIL;
  else if (value == Qtrue) tag = TAG_TRUE;
  else if (value == Qfalse) tag = TAG_FALSE;
  else if (FIXNUM_P(value)) { tag = TAG_INTEGER; number = (int64_t)FIX2LONG(value); }
  else if (RB_TYPE_P(value, T_STRING)) { tag = TAG_STRING; text = RSTRING_PTR(value); len = (size_t)RSTRING_LEN(value); }
  else if (SYMBOL_P(value)) {
    VALUE s = rb_sym2str(value);
    tag = TAG_SYMBOL; text = RSTRING_PTR(s); len = (size_t)RSTRING_LEN(s);
  } else {
    text = rb_obj_classname(value); len = strlen(text);
  }
  if (fxcm_set(ctx->config, ctx->section, StringValueCStr(name), tag, (const unsigned char *)text, len, number,
               &ctx->error, &ctx->error_len))
    return ST_STOP;
  return ST_CONTINUE;
}

static void set_section(fxcm_config *config, VALUE options, const char *section) {
  SetCtx ctx;
  VALUE hash = rb_hash_lookup(options, ID2SYM(rb_intern(section)));
  if (NIL_P(hash)) return;
  if (!RB_TYPE_P(hash, T_HASH))
    rb_raise(rb_eTypeError, "%s options must be a Hash; got %s", section, rb_obj_classname(hash));
  ctx.config = config;
  ctx.section = section;
  ctx.error = NULL;
  ctx.error_len = 0;
  rb_hash_foreach(hash, set_one, (VALUE)&ctx);
  if (ctx.error) raise_text(ctx.error, ctx.error_len);
}

static void set_plugins(fxcm_config *config, VALUE plugins) {
  VALUE sh, theme, path;
  ID id_theme = rb_intern("theme");
  unsigned char *error = NULL;
  size_t error_len = 0;
  if (NIL_P(plugins)) return;
  if (!RB_TYPE_P(plugins, T_HASH))
    rb_raise(rb_eTypeError, "plugins must be a Hash; got %s", rb_obj_classname(plugins));
  sh = rb_hash_lookup(plugins, ID2SYM(rb_intern("syntax_highlighter")));
  if (NIL_P(sh)) return;
  if (!RB_TYPE_P(sh, T_HASH))
    rb_raise(rb_eTypeError, "syntax_highlighter must be a Hash; got %s", rb_obj_classname(sh));
  theme = rb_hash_lookup2(sh, ID2SYM(id_theme), Qundef);
  if (theme == Qundef) theme = rb_utf8_str_new_cstr("base16-ocean.dark");
  else if (NIL_P(theme)) rb_raise(rb_eTypeError, "syntax_highlighter theme cannot be nil");
  else if (!RB_TYPE_P(theme, T_STRING))
    rb_raise(rb_eTypeError, "syntax_highlighter theme must be a String; got %s", rb_obj_classname(theme));
  path = rb_hash_lookup(sh, ID2SYM(rb_intern("path")));
  if (NIL_P(path)) path = rb_utf8_str_new_cstr("");
  else if (!RB_TYPE_P(path, T_STRING))
    rb_raise(rb_eTypeError, "syntax_highlighter path must be a String; got %s", rb_obj_classname(path));
  if (fxcm_highlighter(config, (const unsigned char *)RSTRING_PTR(theme), (size_t)RSTRING_LEN(theme),
                       (const unsigned char *)RSTRING_PTR(path), (size_t)RSTRING_LEN(path), &error, &error_len))
    raise_text(error, error_len);
}

/* Commonmarker#commonmark_init(options, plugins), called from initialize */
static VALUE cm_init(VALUE self, VALUE options, VALUE plugins) {
  Instance *in;
  TypedData_Get_Struct(self, Instance, &instance_type, in);
  if (in->config) rb_raise(rb_eRuntimeError, "Commonmarker instance is already initialized");
  if (!NIL_P(options) && !RB_TYPE_P(options, T_HASH))
    rb_raise(rb_eTypeError, "options must be a Hash; got %s", rb_obj_classname(options));
  if (!NIL_P(plugins) && !RB_TYPE_P(plugins, T_HASH))
    rb_raise(rb_eTypeError, "plugins must be a Hash; got %s", rb_obj_classname(plugins));
  in->config = fxcm_new();
  if (!NIL_P(options)) {
    set_section(in->config, options, "parse");
    set_section(in->config, options, "render");
    set_section(in->config, options, "extension");
  }
  set_plugins(in->config, plugins);
  return Qnil;
}

static fxcm_config *config_of(VALUE self) {
  Instance *in;
  TypedData_Get_Struct(self, Instance, &instance_type, in);
  if (!in->config)
    rb_raise(rb_eRuntimeError, "Commonmarker instance was not initialized; create it with Commonmarker.new");
  return in->config;
}

static VALUE render(VALUE self, VALUE text,
                    int (*how)(const fxcm_config *, const unsigned char *, size_t, unsigned char **, size_t *)) {
  fxcm_config *config = config_of(self);
  unsigned char *out = NULL;
  size_t out_len = 0;
  VALUE result;
  StringValue(text);
  if (how(config, (const unsigned char *)RSTRING_PTR(text), (size_t)RSTRING_LEN(text), &out, &out_len))
    raise_text(out, out_len);
  result = rb_utf8_str_new((const char *)out, (long)out_len);
  fxcm_text_free(out, out_len);
  return result;
}

/* Commonmarker#commonmark_to_html(text) */
static VALUE cm_to_html(VALUE self, VALUE text) { return render(self, text, fxcm_to_html); }

/* Commonmarker#commonmark_to_commonmark(text) */
static VALUE cm_to_commonmark(VALUE self, VALUE text) { return render(self, text, fxcm_to_commonmark); }

static VALUE cm_no_node(VALUE self, VALUE arg) {
  (void)self; (void)arg;
  rb_raise(rb_eNotImpError, "Commonmarker::Node is not there on Fluxpinel: use to_html or to_commonmark with a String");
  return Qnil;
}

static void default_one(void *ctx, const char *section, const char *key, int tag,
                        const unsigned char *text, size_t len, int64_t number) {
  VALUE options = (VALUE)ctx;
  VALUE sec = ID2SYM(rb_intern(section));
  VALUE hash = rb_hash_lookup(options, sec);
  VALUE value = Qnil;
  if (NIL_P(hash)) {
    hash = rb_hash_new();
    rb_hash_aset(options, sec, hash);
  }
  if (tag == TAG_TRUE) value = Qtrue;
  else if (tag == TAG_FALSE) value = Qfalse;
  else if (tag == TAG_INTEGER) value = LONG2NUM((long)number);
  else if (tag == TAG_STRING) value = rb_utf8_str_new((const char *)text, (long)len);
  else if (tag == TAG_SYMBOL) value = ID2SYM(rb_intern2((const char *)text, (long)len));
  rb_hash_aset(hash, ID2SYM(rb_intern(key)), value);
}

void Init_commonmarker(void) {
  VALUE mConfig, options, plugins;
  cCommonmarker = rb_define_class("Commonmarker", rb_cObject);
  rb_define_alloc_func(cCommonmarker, instance_alloc);
  rb_define_private_method(cCommonmarker, "commonmark_init", cm_init, 2);
  rb_define_private_method(cCommonmarker, "commonmark_parse", cm_no_node, 1);
  rb_define_private_method(cCommonmarker, "commonmark_to_html", cm_to_html, 1);
  rb_define_private_method(cCommonmarker, "commonmark_to_commonmark", cm_to_commonmark, 1);
  rb_define_private_method(cCommonmarker, "commonmark_render_html", cm_no_node, 1);
  rb_define_private_method(cCommonmarker, "commonmark_render_commonmark", cm_no_node, 1);

  mConfig = rb_define_module_under(cCommonmarker, "Config");
  options = rb_hash_new();
  rb_gc_register_mark_object(options);
  fxcm_defaults(default_one, (void *)options);
  rb_define_const(mConfig, "OPTIONS", options);
  plugins = rb_hash_new();
  rb_hash_aset(plugins, ID2SYM(rb_intern("syntax_highlighter")), Qnil);
  rb_define_const(mConfig, "PLUGINS", plugins);
}
