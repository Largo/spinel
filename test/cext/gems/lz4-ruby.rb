# gem: lz4-ruby 0.3.3
require "lz4-ruby"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hex(s) = s.unpack1("H*")

TEXT = "The quick brown fox jumps over the lazy dog. " * 40
NOISE = (1..3000).map { |i| (i * i * 2654435761 >> 7) & 255 }.pack("C*")
samples = {"empty" => "", "one" => "a", "short" => "hello lz4", "text" => TEXT, "noise" => NOISE, "zeros" => "\0" * 100_000, "utf8" => "gr\u00fc\u00dfe \u65e5\u672c " * 20}
samples.each do |name, data|
  try("compress #{name}") { c = LZ4.compress(data); [c.bytesize, hex(c)[0, 60], c.encoding, LZ4.uncompress(c) == data.b] }
  try("compressHC #{name}") { c = LZ4.compressHC(data); [c.bytesize, hex(c)[0, 60], LZ4.decompress(c) == data.b] }
  try("raw #{name}") { c, n = LZ4::Raw.compress(data); [n, c.bytesize, hex(c)[0, 60], LZ4::Raw.decompress(c, data.bytesize) == [data.b, data.bytesize]] }
  try("raw HC #{name}") { c, n = LZ4::Raw.compressHC(data); [n, c.bytesize, LZ4::Raw.decompress(c, data.bytesize)[1]] }
end
[1, 127, 128, 16_383, 16_384, 70_000].each do |n|
  try("size #{n}") { d = "ab" * (n / 2) + "c" * (n % 2); LZ4.decompress(LZ4.compress(d)) == d && LZ4.decompress(LZ4.compressHC(d)) == d }
end
try("in_size") { LZ4.decompress(LZ4.compress("hello world", 5)) }
try("encoding") { r = LZ4.decompress(LZ4.compress("gr\u00fc\u00dfe"), nil, "UTF-8"); [r, r.encoding, r.valid_encoding?] }
try("binary by default") { r = LZ4.decompress(LZ4.compress("gr\u00fc\u00dfe")); [r, r.encoding] }
try("corrupt") { c = LZ4.compress(TEXT); LZ4.decompress(c[0, c.bytesize - 5]) }
try("garbage") { LZ4.decompress("\x10\xff\xff\xff".b) }
try("no length") { LZ4.decompress("\xff\xff\xff\xff\xff\xff".b) }
try("empty input") { LZ4.decompress("") }
try("corrupt class") do
  LZ4.decompress("\x10\xff\xff".b)
rescue LZ4Internal::Error => e
  [e.class, e.class.superclass, e.message]
end
try("nil") { LZ4.compress(nil) }
try("Integer") { LZ4Internal.compress("", 5, 1) }
try("header") { LZ4Internal.compress(nil, "abc", 3) }

try("raw input_size") { c, = LZ4::Raw.compress("hello world", input_size: 5); LZ4::Raw.decompress(c, 100) }
try("raw input_size too big") { LZ4::Raw.compress("hello", input_size: 6) }
try("raw dest") do
  dest = "\0".b * 100
  c, n = LZ4::Raw.compress("hello hello hello hello", dest: dest)
  [c.equal?(dest), n, dest.bytesize, hex(dest[0, n]), LZ4::Raw.decompress(dest, 50, input_size: n)]
end
try("raw dest too small") { LZ4::Raw.compress(NOISE, dest: "x" * 10) }
try("raw max_output_size") { LZ4::Raw.compress(TEXT, max_output_size: 20) }
try("raw max_output_size over dest") { LZ4::Raw.compress("abc", dest: +"xx", max_output_size: 10) }
try("raw HC dest") { dest = "\0".b * 50; c, n = LZ4::Raw.compressHC("aaaaaaaaaaaaaaaaaaaaaaaaaaaaa", dest: dest); [c.equal?(dest), hex(c[0, n])] }
try("raw HC max_output_size") { LZ4::Raw.compressHC(TEXT, max_output_size: 5) }
packed, = LZ4::Raw.compress(TEXT)
try("raw decompress") { LZ4::Raw.decompress(packed, TEXT.bytesize)[1] }
try("raw decompress, more room") { d, n = LZ4::Raw.decompress(packed, 10_000); [d.bytesize, n, d == TEXT.b] }
try("raw decompress, no room") { LZ4::Raw.decompress(packed, 100) }
try("raw decompress dest") { dest = "\0".b * 2000; d, n = LZ4::Raw.decompress(packed, 1900, dest: dest); [d.equal?(dest), n, d[0, 9], d.bytesize] }
try("raw decompress dest too small") { LZ4::Raw.decompress(packed, 1900, dest: +"small") }
try("raw decompress input_size") { LZ4::Raw.decompress(packed + "tail", 2000, input_size: packed.bytesize)[1] }
try("raw decompress input_size too big") { LZ4::Raw.decompress(packed, 2000, input_size: 10_000) }
try("raw decompress garbage") { LZ4::Raw.decompress("\xff\xff\xff".b, 100) }
try("raw decompress of nothing") { LZ4::Raw.decompress("\0", 0) }
try("raw error") { [LZ4Error.superclass, LZ4Internal::Error.superclass] }
try("module functions") { LZ4Internal.respond_to?(:compress_raw) && LZ4Internal.respond_to?(:decompress_raw) }
try("many") { (0...300).sum { |i| d = "row #{i} " * (i % 17 + 1); LZ4.decompress(LZ4.compress(d)) == d ? 1 : 0 } }
