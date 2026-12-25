require_relative "encodings"

def try
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

Encoding.list.each { |e| p Encodings.describe(e.name) }
p Encodings.describe("binary"), Encodings.describe("latin1"), Encodings.describe("none"), Encodings.describe("sjis")

latin = "gr\u00fc\u00df".encode("ISO-8859-1")
wide = "a\u00fc".encode("UTF-16LE")
kanji = "\u65e5\u672c".encode("Shift_JIS")
texts = ["", "abc", "gr\u00fc\u00df", "\xff\x00".b, latin, wide, kanji, "abc".encode("ISO-8859-1"), "abc".encode("UTF-16BE")]
texts.each { |s| p Encodings.of(s) }
texts.each { |s| p Encodings.copies(s).map { |c| [c, c.encoding, c == s, c.frozen?] } }
texts.each { |a| p texts.map { |b| Encodings.compatible(a, b) } }
texts.each { |a| try { Encodings.check(a, latin) } }
try { Encodings.check(latin, wide) }
try { Encodings.check("\u00fc", "\xff".b) }

s = +"gr\xfc"
try { [Encodings.associate(s, "ISO-8859-1"), s.encoding, s.encode("UTF-8")] }
try { [Encodings.associate(s, Encoding::ASCII_8BIT), s.encoding] }
try { [Encodings.associate(s, "UTF-8"), s.valid_encoding?] }
try { Encodings.associate("frozen".freeze, "ISO-8859-1") }
try { Encodings.associate(s, "none") }
try { t = Encodings.copy_to("\xe9".b, latin); [t, t.encoding] }
try { t = Encodings.copy_to("x\0".b, wide); [t, t.encoding, t.length] }

[["UTF-8", latin], ["UTF-8", wide], ["ISO-8859-1", "\u00fc"], ["UTF-16LE", "ab"], ["UTF-8", "\xff".b], ["ISO-8859-1", "\u65e5"], ["UTF-8", "\u00fc"],
 ["ASCII-8BIT", "\u00fc"], ["UTF-8", "ab".b], [Encoding::Shift_JIS, "\u65e5"]].each do |to, text|
  try { t = Encodings.encode(text, to); [t, t.encoding] }
  try { t = Encodings.export(text, to); [t, t.encoding, t.equal?(text)] }
  try { t = Encodings.conv(text, nil, to); [t, t.encoding, t.equal?(text)] }
end
try { t = Encodings.conv("gr\xfc".b, "ISO-8859-1", "UTF-8"); [t, t.encoding] }
try { t = Encodings.conv("abc".b, "ASCII-8BIT", "UTF-8"); [t, t.encoding] }
try { t = Encodings.conv(latin, "ISO-8859-1", nil); [t, t.encoding, t.equal?(latin)] }
