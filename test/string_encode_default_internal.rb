# String#encode with no encoding goes to Encoding.default_internal, bad bytes
# and characters it has none for replaced; with none set the String stays.
def show(label)
  r = begin
    s = yield
    [s.b, s.encoding, s.valid_encoding?]
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect}"
end
def bad(name) = "a\xFFb".dup.force_encoding(name)
["UTF-16LE", "UTF-8", "ISO-8859-1", nil].each do |internal|
  Encoding.default_internal = internal
  p internal
  show("plain") { "é€".encode }
  show("bad") { "a\xFFb".encode }
  show("bytes") { "a\xFFb".b.encode }
  show("sjis") { bad("Shift_JIS").encode }
  show("invalid nil") { "a\xFFb".encode(invalid: nil) }
  show("replace") { "a\xFFb".encode(invalid: :replace, replace: "!") }
  show("undef") { "a€".encode(undef: :replace) }
  show("xml") { "a<b".encode(xml: :text) }
end
Encoding.default_internal = nil

# default encodings that only the run knows
name = %w[EUC JP].join("-")
Encoding.default_internal = name
p "あ".encode.bytes, Encoding.default_internal
Encoding.default_external = %w[Shift JIS].join("_")
p "あ".encode(Encoding.default_external).bytes
Encoding.default_internal = nil
Encoding.default_external = "UTF-8"
