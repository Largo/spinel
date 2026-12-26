# gem: snappy 0.5.2
require "snappy"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

TEXT = "The quick brown fox jumps over the lazy dog. " * 300
NOISE = (1..20_000).map { |i| (i * i * 2654435761 >> 7) & 255 }.pack("C*")
["", "a", TEXT, NOISE, "gr\u00fc\u00dfe", "\0" * 5000].each_with_index do |s, i|
  try("round #{i}") { c = Snappy.deflate(s); d = Snappy.inflate(c); [c.bytesize, c.encoding, d == s.b, d.encoding, Snappy.valid?(c), c.unpack("C6")] }
end
try("the other names") { [Snappy.uncompress(Snappy.compress("compress")), Snappy.load(Snappy.dump("dump"))] }
try("into a buffer") do
  buffer = +"what was there before"
  packed = Snappy.deflate("abcabcabc" * 10, buffer)
  out = +""
  text = Snappy.inflate(packed, out)
  [packed.equal?(buffer), text.equal?(out), text.bytesize, packed.bytesize]
end
try("invalid") { Snappy.inflate("\xff\xff\xff\xff\xff not") }
try("too long a claim") { Snappy.inflate([0xff, 0xff, 0xff, 0x7f, 0].pack("C*")) }
try("cut") { Snappy.inflate(Snappy.deflate(TEXT)[0..-5]) }
try("valid?") { [Snappy.valid?("abc"), Snappy.valid?(""), Snappy.valid?(Snappy.deflate(""))] }
try("nil") { Snappy.deflate(nil) }
try("no arguments") { Snappy.inflate }
try("frozen buffer") { Snappy.deflate("a", "b".freeze) }
try("the error") { [Snappy::Error.superclass, Snappy::VERSION] }

def packed(*parts, size: Snappy::Writer::DEFAULT_BLOCK_SIZE)
  io = StringIO.new
  Snappy::Writer.new(io, size) { |w| parts.each { |part| w << part } }
  io.string
end
try("writer") { s = packed("foo", :bar, 12); [s.bytesize, s.byteslice(0, 16), s.encoding] }
try("writer blocks") { packed(TEXT, TEXT, NOISE, size: 1000).bytesize }
try("writer by hand") do
  io = StringIO.new
  w = Snappy::Writer.new(io)
  w.write("abc")
  w.flush
  w << "def"
  w.dump!
  size = io.string.bytesize
  s = io.string
  w.close
  [w.block_size, size, Snappy::Reader.new(StringIO.new(s)).read, io.closed?]
end
try("reader") do
  r = Snappy::Reader.new(StringIO.new(packed("foo", "bar", size: 2)))
  [r.magic, r.default_version, r.minimum_compatible_version, r.each.to_a, r.read]
end
try("reader of a plain block") { Snappy::Reader.new(StringIO.new(Snappy.deflate("plain" * 20))).read }
try("each_line") do
  lines = []
  Snappy::Reader.new(StringIO.new(packed("one\ntw", "o\nthree\nfo", "ur", size: 4))).each_line { |line| lines << line }
  lines
end
try("each_line of a separator") { Snappy::Reader.new(StringIO.new(packed("a,b,", "c", size: 2))).each_line(",").to_a }
try("reader block") { seen = nil; Snappy::Reader.new(StringIO.new(packed("x"))) { |r| seen = r.read }; seen }

try("hadoop") do
  c = Snappy::Hadoop.deflate(TEXT)
  [c.bytesize, c.unpack("N2"), Snappy::Hadoop.inflate(c) == TEXT.b]
end
try("hadoop blocks") { c = Snappy::Hadoop.deflate(NOISE, 4096); [c.bytesize, Snappy::Hadoop.inflate(c) == NOISE.b] }
try("hadoop reader") do
  io = StringIO.new
  w = Snappy::Hadoop::Writer.new(io, 10)
  w << "0123456789abcdef"
  w.write("tail")
  w.flush
  r = Snappy::Hadoop::Reader.new(StringIO.new(io.string))
  r.each.to_a
end
try("many") { (0...500).sum { |i| Snappy.inflate(Snappy.deflate("row #{i} " * (i % 40))).bytesize } }
