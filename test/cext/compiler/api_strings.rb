require_relative "api_strings"
S = ApiStrings

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}#{r.is_a?(String) ? " #{r.encoding} #{r.frozen?}" : ""}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Texty
  def to_str = "texty"
  def to_s = "shown"
end
class Pathy
  def to_path = "a/path"
end
BYTES = "a\xffb".b
WIDE = "h\u00e9llo \u65e5\u672c"
BROKEN = "a\xffb".dup.force_encoding("UTF-8")

%w[str_append str_buf_append str_concat].each_with_index do |name, i|
  call = [S.method(:str_append), S.method(:str_buf_append), S.method(:str_concat)][i]
  try(name) { s = +"abc"; [call.(s, "def").equal?(s), s] }
  try("#{name} wide") { call.(+"abc", WIDE) }
  try("#{name} to wide") { call.(+WIDE, "abc") }
  try("#{name} itself") { s = +"ab"; call.(s, s) }
  next if i == 1   # CRuby takes what it gets for a String here
  try("#{name} to_str") { call.(+"abc ", Texty.new) }
  try("#{name} mixed") { call.(+WIDE, BYTES) }
  try("#{name} bytes") { call.("a".b, WIDE) }
  try("#{name} nil") { call.(+"abc", nil) }
  try("#{name} frozen") { call.("abc".freeze, "d") }
end
try("concat a code point") { [S.str_concat(+"a", 98), S.str_concat(+"a", 0x65e5)] }
try("concat a bad code point") { S.str_concat(+"a", -1) }
try("times") { [S.str_times("ab", 3), S.str_times("ab", 0)] }
try("times negative") { S.str_times("ab", -1) }
try("times type") { S.str_times("ab", "x") }
try("equal") { [S.str_equal("a", "a"), S.str_equal("a", "b"), S.str_equal("a", nil), S.str_equal("a", :a), S.str_equal("a", "a".b), S.str_equal(WIDE, WIDE.b)] }
try("cmp") { [S.str_cmp("a", "b"), S.str_cmp("b", "a"), S.str_cmp("a", "a"), S.str_cmp("a", "ab"), S.str_cmp("", ""), S.str_cmp("\xff", "a")] }
try("scrub") { [S.str_scrub("fine", nil), S.str_scrub(BROKEN, nil), S.str_scrub(BROKEN, "?")] }
try("scrub type") { S.str_scrub(BROKEN, 5) }
try("length") { [S.str_length(WIDE), S.str_length(BYTES), S.str_length(""), S.str_strlen(WIDE), S.str_strlen(BYTES)] }
try("offset") { (0..9).map { |i| S.str_offset(WIDE, i) } }
try("subseq") { [S.str_subseq("hello", 1, 3), S.str_subseq(WIDE, 1, 2), S.str_subseq("hello", 5, 0), S.str_subseq(BYTES, 1, 1)] }
try("split") { [S.str_split("a,b,,c,,", ","), S.str_split("a b  c", " "), S.str_split("abc", ""), S.str_split("", ","), S.str_split(WIDE, " ")] }
try("inspect") { [S.str_inspect("a\n\"\#{x}\e"), S.str_inspect(WIDE), S.str_inspect(BYTES), S.str_inspect(BROKEN)] }
try("dump") { [S.str_dump("a\n\"\#{x}\e"), S.str_dump(WIDE), S.str_dump(BYTES)] }
try("to_str") { [S.str_to_str("a"), S.str_to_str(Texty.new)] }
try("to_str nil") { S.str_to_str(nil) }
try("to_str type") { S.str_to_str(5) }
try("String") { [S.String("a"), S.String(Texty.new), S.String(5), S.String(nil), S.String(:a), S.String([1])] }
try("shared") { s = +"abc"; t = S.str_new_shared(s); s << "d"; [s, t] }
try("export") { S.str_export(+"abc") }
try("interned") { a = S.str_to_interned_str(+"abc"); [a, a.frozen?] }
try("locktmp") { s = +"abc"; [S.str_locktmp(s).equal?(s), S.str_unlocktmp(s).equal?(s)] }
try("static") { S.str_new_static }

[:interned_str, :usascii_str_new, :external_str_new, :locale_str_new, :filesystem_str_new].each_with_index do |name, i|
  made = [S.method(:interned_str), S.method(:usascii_str_new), S.method(:external_str_new), S.method(:locale_str_new), S.method(:filesystem_str_new)][i]
  cstr = [S.method(:interned_str_cstr), S.method(:usascii_str_new_cstr), S.method(:external_str_new_cstr), S.method(:locale_str_new_cstr), S.method(:filesystem_str_new_cstr)][i]
  try("#{name}") { made.("abc").then { |s| [s, s.frozen?, s.bytesize] } }
  try("#{name} null") { made.("a\0c") == "a\0c" }
  try("#{name} empty") { made.("") == "" }
  try("#{name} cstr") { cstr.("abc") == "abc" }
end
try("wide") { [S.external_str_new(WIDE), S.locale_str_new(WIDE), S.filesystem_str_new_cstr(WIDE), S.external_with_enc(WIDE)] }
try("NULL") { S.str_new_cstr(nil) }
try("cat NULL") { S.str_cat_cstr(+"abc", nil) }
try("cat cstr") { S.str_cat_cstr(+"abc", "def") }

try("format") { [S.str_format("%05d|%s|%-4s|", [42, "x", :y]), S.str_format("%s", [WIDE]), S.str_format("plain", []), S.str_format("%p %x", [nil, 255])] }
try("format too few") { S.str_format("%d %d", [1]) }
try("format type") { S.str_format("%d", ["x"]) }
try("catf") { S.str_catf(+"<", 5) }
try("catf wide") { S.str_catf(+WIDE, 5) }
try("catf frozen") { S.str_catf("abc".freeze, 5) }
try("enc_sprintf") { S.enc_sprintf(:sym).map { |s| [s, s.encoding] } }
try("value widths") { [S.value_widths("a\u00F1b"), S.value_widths(:symbol), S.value_widths(nil)] }
try("raise widths") { S.raise_widths("abcdef") }
try("catf bytes") { ["\xFF\xFE".b, "\xFF".b, +"\u00E9"].map { |s| s = S.str_catf_value(s, "\u00E8"); [s, s.encoding] } }
try("catf bytes and ASCII") { s = S.str_catf_value("\xFF".b, :abc); [s, s.encoding] }
try("vsprintf") { [S.vsprintf([1, "a"]), S.vsprintf(WIDE), S.vsprintf(nil)] }

try("find") { %w[UTF-8 utf-8 ASCII-8BIT BINARY US-ASCII ascii].map { |n| S.enc_find(n) } }
try("to_encoding") { [S.to_encoding("utf-8"), S.to_encoding(Encoding::BINARY), S.to_encoding(Encoding::UTF_8), S.to_encoding(Texty.new)] }
try("to_encoding none") { S.to_encoding("no-such") }
try("to_encoding type") { S.to_encoding(5) }
try("to_encoding_index") { [S.to_encoding_index("utf-8"), S.to_encoding_index(Encoding::BINARY), S.to_encoding_index("no-such")] }
try("defaults") { S.enc_defaults }
try("compatible") { [S.enc_compatible("a", WIDE), S.enc_compatible(WIDE, "a"), S.enc_compatible("a", "a".b), S.enc_compatible("a".b, "a"), S.enc_compatible(WIDE, BYTES), S.enc_compatible("", BYTES), S.enc_compatible(WIDE, "".b), S.enc_compatible("a".b, WIDE)] }
try("compatible symbols") { [S.enc_compatible(:a, WIDE), S.enc_compatible(WIDE, :a)] }
try("check") { [S.enc_check("a", WIDE), S.enc_check(WIDE, "a")] }
try("check none") { S.enc_check(WIDE, BYTES) }
try("copy") { S.enc_copy(+"abc", BYTES).encoding }
try("ascii only") { [S.enc_asciionly("abc"), S.enc_asciionly(WIDE), S.enc_asciionly(BYTES), S.enc_asciionly(""), S.enc_asciicompat(WIDE)] }
try("mbminlen") { S.enc_mbminlen }
try("symname") { %w[abc a_b? a! a= @a @@a $a A + [] []= a-b 1a ?a a? == ! !~ <=>].map { |n| S.enc_symname(n) } }
try("symname odd") { ["", "a b", "\u00e9", "a?b", "@", "$1", "$-w"].map { |n| S.enc_symname(n) } }
try("enc cstr") { S.enc_str_new_cstr(WIDE).map { |s| [s, s.encoding] } }
try("buf_cat") { S.enc_str_buf_cat(+"abc", WIDE) }
try("conv") { [S.str_conv_enc("abc".b), S.str_conv_enc(WIDE), S.str_conv_enc(BYTES)].map { |l| l.map { |s| [s, s.encoding] } } }
try("encoding") { [S.obj_encoding("a"), S.obj_encoding(BYTES), S.obj_encoding(:a), S.obj_encoding(Encoding::UTF_8)] }
try("path") { [S.get_path("x"), S.get_path(Pathy.new), S.get_path(Texty.new), S.str_encode_ospath("a/b")] }
try("path type") { S.get_path(5) }
try("path null") { S.get_path("a\0b") }
try("string_value_ptr") { [S.string_value_ptr(["one"]), S.string_value_ptr([Texty.new])] }
try("string_value_ptr type") { S.string_value_ptr([5]) }
