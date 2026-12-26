# gem: zstd-ruby 2.1.0
require "zstd-ruby"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

TEXT = "The quick brown fox jumps over the lazy dog. " * 200
NOISE = (1..20_000).map { |i| (i * i * 2654435761 >> 7) & 255 }.pack("C*")
DICTIONARY = "the quick brown dictionary jumps over the lazy fox and the dog of words"
try("version") { [Zstd::VERSION, Zstd.zstd_version] }
["", "a", TEXT, NOISE, "gr\u00fc\u00dfe", "\0" * 5000].each_with_index do |s, i|
  try("round #{i}") { c = Zstd.compress(s); d = Zstd.decompress(c); [c.bytesize, c.encoding, d == s.b, d.encoding, c.unpack("C6")] }
end
[-5, 1, 3, 9, 19, nil].each { |level| try("level #{level.inspect}") { c = Zstd.compress(TEXT, level: level); [c.bytesize, Zstd.decompress(c) == TEXT.b] } }
try("level a String") { Zstd.compress("a", level: "3") }
try("unknown keyword") { Zstd.compress("a", lvl: 3) }
try("no arguments") { Zstd.compress }
try("nil") { Zstd.compress(nil) }
try("not a frame") { Zstd.decompress("not a frame at all") }
try("truncated") { Zstd.decompress(Zstd.compress(NOISE)[0, 3000]) }
try("corrupt") { s = Zstd.compress(TEXT); s.setbyte(20, s.getbyte(20) ^ 0x55); s.setbyte(9, 0xff); Zstd.decompress(s) }
try("frames") { Zstd.decompress(Zstd.compress("one ") + Zstd.compress("two ") + "junk" + Zstd.compress("three")) }

try("dict String") do
  c = Zstd.compress("the quick dog", dict: DICTIONARY)
  [c.bytesize < Zstd.compress("the quick dog").bytesize, Zstd.decompress(c, dict: DICTIONARY), (Zstd.decompress(c) rescue $!.class)]
end
try("dict objects") do
  cdict = Zstd::CDict.new(DICTIONARY)
  high = Zstd::CDict.new(DICTIONARY, 19)
  ddict = Zstd::DDict.new(DICTIONARY)
  [cdict, high].map { |d| Zstd.decompress(Zstd.compress("the lazy brown fox", dict: d), dict: ddict) }
end
try("dict of another type") { Zstd.compress("a", dict: 5) }
try("a DDict to compress") { Zstd.compress("a", dict: Zstd::DDict.new(DICTIONARY)) }
try("a CDict to decompress") { Zstd.decompress(Zstd.compress("a"), dict: Zstd::CDict.new(DICTIONARY)) }
try("dup of a dict") { Zstd::CDict.new(DICTIONARY).dup }
try("dict level") { Zstd::CDict.new(DICTIONARY, "x") }

try("skippable") do
  data = Zstd.compress("payload")
  framed = Zstd.write_skippable_frame(data, "sample data")
  [Zstd.read_skippable_frame(framed), Zstd.read_skippable_frame(data), Zstd.decompress(framed + data)]
end
try("skippable variant") { Zstd.write_skippable_frame("abc", "sample", magic_variant: 3).unpack("C*") }
try("skippable variant too big") { Zstd.write_skippable_frame("abc", "sample", magic_variant: 99) }

try("streaming") do
  s = Zstd::StreamingCompress.new
  s << "abc" << "def"
  out = s.flush
  s << "ghi"
  out << s.finish
  [Zstd.decompress(out), out.bytesize]
end
try("streaming compress") do
  s = Zstd::StreamingCompress.new(level: 5)
  out = +"".b
  NOISE.scan(/.{1,700}/mn).each { |part| out << s.compress(part) }
  out << s.finish
  [out.bytesize, Zstd.decompress(out) == NOISE.b]
end
try("streaming write") do
  s = Zstd::StreamingCompress.new
  n = s.write("one", " two", " three")
  s.puts("line", ["a", ["b"]], 3, "ended\n")
  s.print("printed", 1)
  s.printf(" %03d %s", 7, :formatted)
  s.puts
  [n, Zstd.decompress(s.finish)]
end
try("streaming dict") do
  s = Zstd::StreamingCompress.new(dict: Zstd::CDict.new(DICTIONARY), level: 1)
  s << "the lazy dictionary"
  packed = s.finish
  d = Zstd::StreamingDecompress.new(dict: Zstd::DDict.new(DICTIONARY))
  e = Zstd::StreamingDecompress.new(dict: DICTIONARY)
  [d.decompress(packed), e.decompress(packed)]
end
try("streaming constants") { [Zstd::StreamingCompress::CONTINUE, Zstd::StreamingCompress::FLUSH, Zstd::StreamingCompress::END] }
try("streaming nil") { Zstd::StreamingCompress.new << nil }
try("streaming compress nil") { Zstd::StreamingCompress.new.compress(nil) }

PACKED = Zstd.compress(TEXT + NOISE)
try("streaming decompress") do
  d = Zstd::StreamingDecompress.new
  states = [d.frame_complete?]
  out = +"".b
  PACKED.scan(/.{1,1000}/mn).each { |part| out << d.decompress(part); states << d.frame_complete? }
  [out == (TEXT.b + NOISE.b), states.first, states[1], states.last, states.size]
end
try("streaming frames") { Zstd::StreamingDecompress.new.decompress(Zstd.compress("one ") + Zstd.compress("two")) }
try("with_pos") do
  d = Zstd::StreamingDecompress.new
  two = Zstd.compress("abc") + Zstd.compress("def")
  a, n = d.decompress_with_pos(two)
  b, m = d.decompress_with_pos(two[n..])
  [a, n, b, m, d.frame_complete?]
end
try("streaming corrupt") { d = Zstd::StreamingDecompress.new; [(d.decompress("garbage in") rescue $!.message), d.frame_complete?] }

try("writer and reader") do
  io = StringIO.new("".b)
  w = Zstd::StreamWriter.new(io, level: 3)
  w.write("abc", "def")
  w.write(TEXT)
  w.finish
  io.rewind
  r = Zstd::StreamReader.new(io)
  parts = [r.read(3), r.read(4), r.eof?, r.read(0), r.read.bytesize, r.read(1), r.eof, r.read]
  parts << r.close
end
try("reader small chunks") do
  r = Zstd::StreamReader.new(StringIO.new(PACKED), chunk_size: 7)
  out = +"".b
  buffer = +"".b
  while r.read(900, buffer)
    out << buffer
  end
  [out == (TEXT.b + NOISE.b), buffer]
end
try("reader errors") { [(Zstd::StreamReader.new(StringIO.new, chunk_size: 0) rescue $!.message), (Zstd::StreamReader.new(StringIO.new).read(-1) rescue $!.message)] }
try("writer closes") { io = StringIO.new("".b); w = Zstd::StreamWriter.new(io); w.write("x"); w.close; [io.closed?, Zstd.decompress(io.string)] }
try("many") { (0...300).sum { |i| Zstd.decompress(Zstd.compress("row #{i} " * (i % 40))).bytesize } }
