/* yaml.c -- the plain part of YAML, read natively.
 *
 * The psych package of spinel is a parser in Ruby, about twenty times as
 * slow here as libyaml: the locale files of a Rails application took most
 * of its start. Psych.__fx_yaml_plain__ (called by lib/fluxpinel/psych.rb
 * ahead of the parser) reads what such files consist of: block mappings
 * and sequences, plain, quoted and block scalars, a flow sequence of
 * scalars, comments.
 *
 * It answers [value], or nil for a document with anything else in it (an
 * anchor, an alias, a tag, a merge key, a flow mapping, a tab, a control
 * character) and for each error: the parser in Ruby then reads the document
 * from its start, so every message and position comes from there. The rules
 * are those of the parser (SpParser), and a plain scalar that is not
 * clearly a String or a small Integer goes to SpResolver#tokenize. When
 * unsure, bail out.
 */

#define FX_YAML_DEPTH 200   /* deeper nesting is for the parser in Ruby */

typedef struct {
  const uint8_t *s;
  size_t n, i, ls;       /* the text, the cursor, the start of its line */
  int symbolize, freeze, depth;
  sp_RbVal resolver;
  uint8_t *buf;          /* the scalar being read */
  size_t len, cap;
} FxYaml;

static int fx_yaml_node(FxYaml *y, long parent, int indentless, sp_RbVal *out);

static inline int fx_yaml_at(const FxYaml *y, size_t i) { return i < y->n ? y->s[i] : 0; }
static inline int fx_yaml_blank(const FxYaml *y, size_t i) {
  int b = fx_yaml_at(y, i);
  return b == ' ' || b == '\n' || b == 0;
}
static inline long fx_yaml_col(const FxYaml *y) { return (long)(y->i - y->ls); }

static void fx_yaml_put(FxYaml *y, const void *p, size_t n) {
  if (y->len + n > y->cap) {
    size_t cap = y->cap ? y->cap : 256;
    while (cap < y->len + n) cap *= 2;
    uint8_t *b = realloc(y->buf, cap);
    if (!b) sp_raise_cls("NoMemoryError", "failed to allocate memory");
    y->buf = b;
    y->cap = cap;
  }
  if (n) memcpy(y->buf + y->len, p, n);
  y->len += n;
}

static void fx_yaml_newlines(FxYaml *y, size_t n) {
  while (n--) fx_yaml_put(y, "\n", 1);
}

/* Is every character one that the reader below knows? No tab, no carriage
   return, no control character and none of the other line breaks (U+0085,
   U+2028, U+2029), and the text is UTF-8. So a zero byte means the end. */
static int fx_yaml_text_ok(const uint8_t *s, size_t n) {
  for (size_t i = 0; i < n;) {
    uint8_t c = s[i];
    if (c < 0x80) {
      if ((c < 0x20 && c != '\n') || c == 0x7f) return 0;
      i++;
      continue;
    }
    int w = sp_utf8_valid_len(s + i, n - i);
    if (!w) return 0;
    if (c == 0xC2 && s[i + 1] < 0xA0) return 0;
    if (c == 0xE2 && s[i + 1] == 0x80 && (s[i + 2] == 0xA8 || s[i + 2] == 0xA9)) return 0;
    if (c == 0xEF && s[i + 1] == 0xBF && s[i + 2] >= 0xBE) return 0;
    i += w;
  }
  return 1;
}

static void fx_yaml_spaces(FxYaml *y) {
  while (fx_yaml_at(y, y->i) == ' ') y->i++;
}

static void fx_yaml_newline(FxYaml *y) {
  y->i++;
  y->ls = y->i;
}

/* Nothing but a comment on the rest of the line? */
static int fx_yaml_eol(const FxYaml *y) {
  int b = fx_yaml_at(y, y->i);
  return b == '\n' || b == 0 || (b == '#' && (y->i == 0 || y->s[y->i - 1] == ' ' || y->s[y->i - 1] == '\n'));
}

static void fx_yaml_to_content(FxYaml *y) {
  for (;;) {
    fx_yaml_spaces(y);
    if (fx_yaml_at(y, y->i) == '#')
      while (y->i < y->n && y->s[y->i] != '\n') y->i++;
    if (fx_yaml_at(y, y->i) != '\n') return;
    fx_yaml_newline(y);
  }
}

/* `---` or `...` at the start of the line that starts at i */
static int fx_yaml_marker(const FxYaml *y, size_t i) {
  if (i + 3 > y->n) return 0;
  return (!memcmp(y->s + i, "---", 3) || !memcmp(y->s + i, "...", 3)) && fx_yaml_blank(y, i + 3);
}

static int fx_yaml_ended(const FxYaml *y) {
  return y->i >= y->n || (y->i == y->ls && fx_yaml_marker(y, y->i));
}

static int fx_yaml_entry(const FxYaml *y) {
  return fx_yaml_at(y, y->i) == '-' && fx_yaml_blank(y, y->i + 1);
}

/* The offset of the `:` that makes the text at the cursor a key, or -1. */
static long fx_yaml_key(const FxYaml *y) {
  size_t j = y->i;
  int q = fx_yaml_at(y, j);
  if (q == '"' || q == '\'') {
    for (j++;; j++) {
      int b = fx_yaml_at(y, j);
      if (b == 0 || b == '\n') return -1;
      if (b == '\\' && q == '"') { j++; continue; }
      if (b != q) continue;
      if (q == '\'' && fx_yaml_at(y, j + 1) == '\'') { j++; continue; }
      break;
    }
    j++;
    while (fx_yaml_at(y, j) == ' ') j++;
    return fx_yaml_at(y, j) == ':' && fx_yaml_blank(y, j + 1) ? (long)j : -1;
  }
  for (;; j++) {
    int b = fx_yaml_at(y, j);
    if (b == 0 || b == '\n') return -1;
    if (b == '#' && j > y->i && y->s[j - 1] == ' ') return -1;
    if (b == ':' && fx_yaml_blank(y, j + 1)) return (long)j;
  }
}

/* The buffer as a String. */
static sp_RbVal fx_yaml_string(FxYaml *y) {
  sp_RbVal v = fx_new_string(y->buf, y->len);
  return y->freeze ? sp_poly_freeze(v) : v;
}

static int fx_yaml_is(const FxYaml *y, const char *word) {
  size_t n = strlen(word);
  if (y->len != n) return 0;
  for (size_t i = 0; i < n; i++)
    if ((y->buf[i] | 0x20) != word[i]) return 0;
  return 1;
}

/* The value of the plain scalar in the buffer (SpResolver#tokenize). */
static sp_RbVal fx_yaml_plain_value(FxYaml *y) {
  if (y->len == 0) return sp_box_nil();
  uint8_t c = y->buf[0];
  if (c >= 0x80) return fx_yaml_string(y);
  if ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') {
    int ascii = 1;
    for (size_t i = 0; i < y->len && i < 24; i++) if (y->buf[i] >= 0x80) ascii = 0;
    if (y->len >= 24) return fx_yaml_string(y);   /* more than five characters */
    if (ascii && !memchr(y->buf, '\n', y->len)) {
      if (y->len > 5) return fx_yaml_string(y);
      if (fx_yaml_is(y, "null")) return sp_box_nil();
      if (fx_yaml_is(y, "yes") || fx_yaml_is(y, "true") || fx_yaml_is(y, "on")) return sp_box_bool(1);
      if (fx_yaml_is(y, "no") || fx_yaml_is(y, "false") || fx_yaml_is(y, "off")) return sp_box_bool(0);
      return fx_yaml_string(y);
    }
  }
  else if (c == '%' || c == '(' || c == '<' || c == '/') return fx_yaml_string(y);
  else if (c == '~' && y->len == 1) return sp_box_nil();
  else if (c >= '0' && c <= '9' && y->len <= 18 && (c != '0' || y->len == 1)) {
    sp_int n = 0;
    size_t i = 0;
    while (i < y->len && y->buf[i] >= '0' && y->buf[i] <= '9') n = n * 10 + (y->buf[i++] - '0');
    if (i == y->len) return sp_box_int(n);
  }
  sp_RbVal text = fx_new_string(y->buf, y->len);
  SP_GC_ROOT_RBVAL(text);
  free(y->buf);   /* the call can raise */
  y->buf = NULL;
  y->len = y->cap = 0;
  sp_RbVal v = fx_send(y->resolver, "tokenize", 1, &text);
  SP_GC_ROOT_RBVAL(v);
  if (y->freeze) fx_send(v, "freeze", 0, NULL);
  return v;
}

/* Puts the rest of a plain scalar's line in the buffer, without the blanks
   at its end. A `: ` in it is for the parser in Ruby. */
static int fx_yaml_plain_line(FxYaml *y) {
  size_t start = y->i;
  for (;; y->i++) {
    int b = fx_yaml_at(y, y->i);
    if (b == 0 || b == '\n') break;
    if (b == '#' && y->i > start && y->s[y->i - 1] == ' ') break;
    if (b == ':' && fx_yaml_blank(y, y->i + 1)) return 0;
  }
  size_t end = y->i;
  while (end > start && y->s[end - 1] == ' ') end--;
  fx_yaml_put(y, y->s + start, end - start);
  return 1;
}

static int fx_yaml_plain(FxYaml *y, long parent, sp_RbVal *out) {
  int b = fx_yaml_at(y, y->i);
  if (strchr("@`%,[]{}&*!|>\"'#", b) || (b == '?' && fx_yaml_blank(y, y->i + 1))) return 0;
  y->len = 0;
  if (!fx_yaml_plain_line(y)) return 0;
  for (;;) {
    if (fx_yaml_at(y, y->i) != '\n') break;
    /* a line indented past the parent goes on with the scalar */
    size_t i = y->i, ls = y->ls, blank = 0;
    fx_yaml_newline(y);
    fx_yaml_spaces(y);
    while (fx_yaml_at(y, y->i) == '\n') {
      blank++;
      fx_yaml_newline(y);
      fx_yaml_spaces(y);
    }
    if (fx_yaml_ended(y) || fx_yaml_col(y) <= parent || fx_yaml_at(y, y->i) == '#') {
      y->i = i;
      y->ls = ls;
      break;
    }
    if (fx_yaml_entry(y)) return 0;
    if (blank) fx_yaml_newlines(y, blank);
    else fx_yaml_put(y, " ", 1);
    if (!fx_yaml_plain_line(y)) return 0;
  }
  *out = fx_yaml_plain_value(y);
  return 1;
}

static int fx_yaml_escape(FxYaml *y) {
  int c = fx_yaml_at(y, ++y->i);
  y->i++;
  int width;
  switch (c) {
    case 'a': fx_yaml_put(y, "\a", 1); return 1;
    case 'b': fx_yaml_put(y, "\b", 1); return 1;
    case 't': fx_yaml_put(y, "\t", 1); return 1;
    case 'n': fx_yaml_put(y, "\n", 1); return 1;
    case 'v': fx_yaml_put(y, "\v", 1); return 1;
    case 'f': fx_yaml_put(y, "\f", 1); return 1;
    case 'r': fx_yaml_put(y, "\r", 1); return 1;
    case 'e': fx_yaml_put(y, "\033", 1); return 1;
    case ' ': fx_yaml_put(y, " ", 1); return 1;
    case '"': fx_yaml_put(y, "\"", 1); return 1;
    case '/': fx_yaml_put(y, "/", 1); return 1;
    case '\\': fx_yaml_put(y, "\\", 1); return 1;
    case 'N': fx_yaml_put(y, "\xC2\x85", 2); return 1;
    case '_': fx_yaml_put(y, "\xC2\xA0", 2); return 1;
    case 'L': fx_yaml_put(y, "\xE2\x80\xA8", 3); return 1;
    case 'P': fx_yaml_put(y, "\xE2\x80\xA9", 3); return 1;
    case 'x': width = 2; break;
    case 'u': width = 4; break;
    case 'U': width = 8; break;
    default: return 0;   /* (with \0, which no C string holds) */
  }
  uint32_t n = 0;
  while (width--) {
    int h = fx_yaml_at(y, y->i++);
    if (h >= '0' && h <= '9') h -= '0';
    else if ((h | 0x20) >= 'a' && (h | 0x20) <= 'f') h = (h | 0x20) - 'a' + 10;
    else return 0;
    n = n << 4 | (uint32_t)h;
  }
  if (n == 0 || n > 0x10FFFF || (n >= 0xD800 && n < 0xE000)) return 0;
  uint8_t u[4];
  int w;
  if (n < 0x80) { u[0] = (uint8_t)n; w = 1; }
  else if (n < 0x800) { u[0] = 0xC0 | n >> 6; u[1] = 0x80 | (n & 63); w = 2; }
  else if (n < 0x10000) { u[0] = 0xE0 | n >> 12; u[1] = 0x80 | (n >> 6 & 63); u[2] = 0x80 | (n & 63); w = 3; }
  else { u[0] = 0xF0 | n >> 18; u[1] = 0x80 | (n >> 12 & 63); u[2] = 0x80 | (n >> 6 & 63); u[3] = 0x80 | (n & 63); w = 4; }
  fx_yaml_put(y, u, w);
  return 1;
}

/* The quoted scalar at the cursor into the buffer. */
static int fx_yaml_quoted(FxYaml *y) {
  int q = y->s[y->i++];
  y->len = 0;
  for (;;) {
    size_t start = y->i;
    int b;
    while ((b = fx_yaml_at(y, y->i)) != 0 && b != q && b != '\\' && b != '\n' && b != ' ') y->i++;
    fx_yaml_put(y, y->s + start, y->i - start);
    if (b == 0) return 0;
    if (b == q) {
      y->i++;
      if (q == '"' || fx_yaml_at(y, y->i) != '\'') return 1;
      fx_yaml_put(y, "'", 1);
      y->i++;
    }
    else if (b == '\\') {
      if (q == '\'') { fx_yaml_put(y, "\\", 1); y->i++; }
      else if (fx_yaml_at(y, y->i + 1) == '\n') {
        y->i++;
        fx_yaml_newline(y);
        fx_yaml_spaces(y);
      }
      else if (!fx_yaml_escape(y)) return 0;
    }
    else {
      /* blanks: as they are, or folded when the line ends in them */
      start = y->i;
      fx_yaml_spaces(y);
      if (fx_yaml_at(y, y->i) != '\n') {
        fx_yaml_put(y, y->s + start, y->i - start);
        continue;
      }
      size_t more = 0;
      fx_yaml_newline(y);
      if (fx_yaml_marker(y, y->i)) return 0;
      fx_yaml_spaces(y);
      while (fx_yaml_at(y, y->i) == '\n') {
        more++;
        fx_yaml_newline(y);
        if (fx_yaml_marker(y, y->i)) return 0;
        fx_yaml_spaces(y);
      }
      if (more) fx_yaml_newlines(y, more);
      else fx_yaml_put(y, " ", 1);
    }
  }
}

/* `|` and `>` (SpParser#parse_block_scalar) */
static int fx_yaml_block_scalar(FxYaml *y, long parent, sp_RbVal *out) {
  int folded = y->s[y->i++] == '>', chomp = 0;
  long explicit = 0;
  for (int k = 0; k < 2; k++) {
    int b = fx_yaml_at(y, y->i);
    if ((b == '+' || b == '-') && !chomp) chomp = b == '+' ? 1 : -1;
    else if (b >= '1' && b <= '9' && !explicit) explicit = b - '0';
    else break;
    y->i++;
  }
  fx_yaml_spaces(y);
  if (!fx_yaml_eol(y)) return 0;
  while (y->i < y->n && y->s[y->i] != '\n') y->i++;
  if (y->i < y->n) fx_yaml_newline(y);
  long base = parent < 0 ? 0 : parent;
  long indent = explicit ? (parent < 0 ? explicit : parent + explicit) : 0;
  long max_indent = 0;
  size_t trailing = 0;
  for (;;) {
    while (fx_yaml_at(y, y->i) == ' ' && (indent == 0 || fx_yaml_col(y) < indent)) y->i++;
    if (fx_yaml_col(y) > max_indent) max_indent = fx_yaml_col(y);
    if (fx_yaml_at(y, y->i) != '\n') break;
    trailing++;
    fx_yaml_newline(y);
  }
  if (indent == 0) {
    indent = max_indent;
    if (indent <= base) indent = base + 1;
    if (indent < 1) indent = 1;
  }
  y->len = 0;
  int brk = 0, was_blank = 0;
  while (fx_yaml_col(y) == indent && y->i < y->n) {
    int blank = y->s[y->i] == ' ';
    if (folded && brk && !was_blank && !blank) {
      if (!trailing) fx_yaml_put(y, " ", 1);
    }
    else if (brk) fx_yaml_put(y, "\n", 1);
    brk = 0;
    fx_yaml_newlines(y, trailing);
    trailing = 0;
    was_blank = blank;
    size_t start = y->i;
    while (y->i < y->n && y->s[y->i] != '\n') y->i++;
    fx_yaml_put(y, y->s + start, y->i - start);
    if (y->i >= y->n) break;
    brk = 1;
    fx_yaml_newline(y);
    for (;;) {
      while (fx_yaml_at(y, y->i) == ' ' && fx_yaml_col(y) < indent) y->i++;
      if (fx_yaml_at(y, y->i) != '\n') break;
      trailing++;
      fx_yaml_newline(y);
    }
  }
  if (brk && chomp != -1) fx_yaml_put(y, "\n", 1);
  if (chomp == 1) fx_yaml_newlines(y, trailing);
  if (fx_yaml_col(y) <= indent && y->i < y->n) y->i = y->ls;
  *out = fx_yaml_string(y);
  return 1;
}

/* A flow sequence of scalars, or of such sequences. It may go on after a
   `,` on the next line. */
static int fx_yaml_flow(FxYaml *y, sp_RbVal *out) {
  if (++y->depth > FX_YAML_DEPTH) return 0;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  y->i++;
  for (;;) {
    fx_yaml_spaces(y);
    while (fx_yaml_at(y, y->i) == '\n') {
      fx_yaml_newline(y);
      fx_yaml_spaces(y);
    }
    int b = fx_yaml_at(y, y->i);
    if (b == ']' && sp_PolyArray_length(a) == 0) break;
    if (b == '[') {
      if (!fx_yaml_flow(y, &v)) return 0;
    }
    else if (b == '"' || b == '\'') {
      if (!fx_yaml_quoted(y)) return 0;
      v = fx_yaml_string(y);
    }
    else {
      if (b == 0 || strchr("@`%,]{}&*!|>?:#-", b)) return 0;
      size_t start = y->i;
      while ((b = fx_yaml_at(y, y->i)) != ',' && b != ']') {
        if (b == 0 || strchr("[{}:#\n", b)) return 0;
        y->i++;
      }
      size_t end = y->i;
      while (y->s[end - 1] == ' ') end--;
      y->len = 0;
      fx_yaml_put(y, y->s + start, end - start);
      v = fx_yaml_plain_value(y);
    }
    sp_PolyArray_push(a, v);
    fx_yaml_spaces(y);
    b = fx_yaml_at(y, y->i);
    if (b == ']') break;
    if (b != ',') return 0;
    y->i++;
  }
  y->i++;
  y->depth--;
  *out = sp_box_poly_array(a);
  if (y->freeze) sp_poly_freeze(*out);
  return 1;
}

/* A node that is no block collection, at the cursor. */
static int fx_yaml_scalar(FxYaml *y, long parent, sp_RbVal *out) {
  int b = fx_yaml_at(y, y->i);
  if (b == '|' || b == '>') return fx_yaml_block_scalar(y, parent, out);
  if (b == '"' || b == '\'') {
    if (!fx_yaml_quoted(y)) return 0;
    *out = fx_yaml_string(y);
  }
  else if (b == '[') {
    if (!fx_yaml_flow(y, out)) return 0;
  }
  else return fx_yaml_plain(y, parent, out);
  fx_yaml_spaces(y);
  return fx_yaml_eol(y);
}

/* The key at the cursor, whose `:` is at colon, as the Hash takes it. */
static int fx_yaml_read_key(FxYaml *y, long colon, sp_RbVal *out) {
  int b = fx_yaml_at(y, y->i), text = 1;
  if (b == '"' || b == '\'') {
    if (!fx_yaml_quoted(y)) return 0;
  }
  else {
    if (strchr("@`%,[]{}&*!|>#", b) || (b == '?' && fx_yaml_blank(y, y->i + 1))) return 0;
    size_t end = (size_t)colon;
    while (end > y->i && y->s[end - 1] == ' ') end--;
    if (end == y->i) return 0;
    y->len = 0;
    fx_yaml_put(y, y->s + y->i, end - y->i);
    if (y->len == 2 && !memcmp(y->buf, "<<", 2)) return 0;
    text = 0;
  }
  y->i = (size_t)colon + 1;
  sp_RbVal k = text ? fx_new_string(y->buf, y->len) : fx_yaml_plain_value(y);
  if (sp_rbval_is_string(k)) {
    if (y->symbolize) {
      const char *name = sp_rbval_string_bytes(k);
      k = sp_box_sym(sp_sym_intern_n(name, sp_str_byte_len(name)));
    }
    else sp_poly_freeze(k);
  }
  *out = k;
  return 1;
}

/* A block mapping; the first key is at the cursor. */
static int fx_yaml_mapping(FxYaml *y, long indent, sp_RbVal *out) {
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_RbVal k = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(k);
  SP_GC_ROOT_RBVAL(v);
  for (;;) {
    long colon = fx_yaml_key(y);
    if (colon < 0 || fx_yaml_entry(y) || !fx_yaml_read_key(y, colon, &k)) return 0;
    v = sp_box_nil();
    fx_yaml_spaces(y);
    if (fx_yaml_eol(y)) {
      fx_yaml_to_content(y);
      if (!fx_yaml_node(y, indent, 1, &v)) return 0;
    }
    else if (fx_yaml_at(y, y->i) == '!') {
      /* `! 'text'`, as older locale files have it: the text decides */
      y->i++;
      if (fx_yaml_at(y, y->i) != ' ') return 0;
      fx_yaml_spaces(y);
      int b = fx_yaml_at(y, y->i);
      if ((b != '"' && b != '\'') || !fx_yaml_quoted(y)) return 0;
      fx_yaml_spaces(y);
      if (!fx_yaml_eol(y)) return 0;
      v = fx_yaml_plain_value(y);
    }
    else if (fx_yaml_entry(y) || !fx_yaml_scalar(y, indent, &v)) return 0;
    sp_PolyPolyHash_set(h, k, v);
    fx_yaml_to_content(y);
    if (fx_yaml_ended(y) || fx_yaml_col(y) < indent) break;
    if (fx_yaml_col(y) > indent) return 0;
  }
  *out = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
  if (y->freeze) sp_poly_freeze(*out);
  return 1;
}

static int fx_yaml_sequence(FxYaml *y, long indent, int indentless, sp_RbVal *out) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  for (;;) {
    y->i++;
    fx_yaml_spaces(y);
    if (fx_yaml_eol(y)) fx_yaml_to_content(y);
    v = sp_box_nil();
    if (!fx_yaml_node(y, indent, 0, &v)) return 0;
    sp_PolyArray_push(a, v);
    fx_yaml_to_content(y);
    if (fx_yaml_ended(y) || fx_yaml_col(y) < indent) break;
    if (fx_yaml_col(y) > indent) return 0;
    if (!fx_yaml_entry(y)) {
      if (indentless) break;
      return 0;
    }
  }
  *out = sp_box_poly_array(a);
  if (y->freeze) sp_poly_freeze(*out);
  return 1;
}

/* The node at the cursor inside a parent at column parent; nil where the
   text goes on at or left of that column. indentless: a sequence may stand
   at the parent's own column, as the value of its key. */
static int fx_yaml_node(FxYaml *y, long parent, int indentless, sp_RbVal *out) {
  *out = sp_box_nil();
  if (fx_yaml_ended(y)) return 1;
  long c = fx_yaml_col(y);
  int entry = fx_yaml_entry(y), ok;
  if (c <= parent && !(indentless && entry && c == parent)) return 1;
  if (++y->depth > FX_YAML_DEPTH) return 0;
  if (entry) ok = fx_yaml_sequence(y, c, c == parent, out);
  else if (strchr("&*![{|>", fx_yaml_at(y, y->i)))
    ok = strchr("[|>", fx_yaml_at(y, y->i)) && fx_yaml_scalar(y, parent, out);
  else if (fx_yaml_key(y) >= 0) ok = fx_yaml_mapping(y, c, out);
  else ok = fx_yaml_scalar(y, parent, out);
  y->depth--;
  return ok;
}

/* Psych.__fx_yaml_plain__(text, resolver, symbolize_names, freeze) */
static sp_RbVal fx_yaml_plain_load(sp_RbVal *argv) {
  sp_RbVal none = sp_box_nil(), v = none;
  if (!sp_rbval_is_string(argv[0])) return none;
  /* the reader calls Ruby (tokenize), so it reads a copy that no other
     code holds */
  const char *given = sp_rbval_string_bytes(argv[0]);
  if (!given || sp_str_is_binary(given)) return none;
  size_t n = sp_str_byte_len(given);
  if (!fx_yaml_text_ok((const uint8_t *)given, n)) return none;
  sp_RbVal copy = fx_new_string((const uint8_t *)given, n);
  SP_GC_ROOT_RBVAL(copy);
  SP_GC_ROOT_RBVAL(v);
  FxYaml y = { .s = (const uint8_t *)sp_rbval_string_bytes(copy), .n = n, .resolver = argv[1],
               .symbolize = sp_poly_truthy(argv[2]), .freeze = sp_poly_truthy(argv[3]) };
  int ok = 0;
  fx_yaml_to_content(&y);
  if (y.i == y.ls && y.i + 3 <= y.n && !memcmp(y.s + y.i, "---", 3) && fx_yaml_blank(&y, y.i + 3)) {
    y.i += 3;
    fx_yaml_spaces(&y);
    if (!fx_yaml_eol(&y)) return none;
    fx_yaml_to_content(&y);
  }
  /* a document that is one scalar, or empty, is for the parser in Ruby */
  if (!fx_yaml_ended(&y) && fx_yaml_at(&y, y.i) != '%' && (fx_yaml_entry(&y) || fx_yaml_key(&y) >= 0))
    ok = fx_yaml_node(&y, -1, 0, &v) && fx_yaml_ended(&y);
  free(y.buf);
  if (!ok) return none;
  sp_PolyArray *box = sp_PolyArray_new();
  SP_GC_ROOT(box);
  sp_PolyArray_push(box, v);
  return sp_box_poly_array(box);
}
