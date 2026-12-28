# gem: brotli 0.9.3
require "brotli"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hex(s) = s.unpack1("H*")

TEXT = "Brotli is a generic-purpose lossless compression algorithm. " * 30
NOISE = (1..20_000).map { |i| (i * i * 2654435761 >> 7) & 255 }.pack("C*")
try("version") { [Brotli.version, Brotli::VERSION] }
{"empty" => "", "one" => "a", "short" => "hello", "text" => TEXT, "noise" => NOISE, "zeros" => "\0" * 200_000, "utf8" => "gr\u00fc\u00dfe \u65e5\u672c " * 20}.each do |name, data|
  try("deflate #{name}") { c = Brotli.deflate(data); [c.bytesize, hex(c)[0, 60], c.encoding, Brotli.inflate(c) == data.b, Brotli.inflate(c).encoding] }
end
(0..11).each { |q| try("quality #{q}") { c = Brotli.deflate(TEXT, quality: q); [c.bytesize, Brotli.inflate(c) == TEXT] } }
[10, 16, 24].each { |w| try("lgwin #{w}") { c = Brotli.deflate(NOISE + NOISE, lgwin: w); [c.bytesize, Brotli.inflate(c) == NOISE + NOISE] } }
[0, 16, 24].each { |b| try("lgblock #{b}") { c = Brotli.deflate(TEXT, lgblock: b); [c.bytesize, Brotli.inflate(c) == TEXT] } }
%i[generic text font].each { |m| try("mode #{m}") { c = Brotli.deflate(TEXT, mode: m); [c.bytesize, Brotli.inflate(c) == TEXT] } }
try("all options") { Brotli.inflate(Brotli.deflate(TEXT, mode: :text, quality: 5, lgwin: 18, lgblock: 17)) == TEXT }
try("nil options") { Brotli.deflate(TEXT, mode: nil, quality: nil, lgwin: nil, lgblock: nil) == Brotli.deflate(TEXT) }
try("options nil") { Brotli.deflate("a", nil) == Brotli.deflate("a") }
try("a Hash of options") { opts = {quality: 3}; Brotli.deflate(TEXT, opts) == Brotli.deflate(TEXT, quality: 3) }
[{quality: 12}, {quality: -1}, {quality: "5"}, {quality: 1.0}, {lgwin: 9}, {lgwin: 25}, {lgblock: 15}, {lgblock: "x"}, {mode: :none}, {mode: "text"}].each do |opts|
  try("bad #{opts}") { Brotli.deflate("a", **opts) }
end
try("deflate nil") { Brotli.deflate(nil) }
try("deflate Integer") { Brotli.deflate(42) }
try("deflate options Array") { Brotli.deflate("a", [1]) }
try("deflate no arguments") { Brotli.deflate }
try("inflate garbage") { Brotli.inflate("\xff\xfe\xfd\xfc".b * 4) }
try("inflate truncated") { c = Brotli.deflate(TEXT); Brotli.inflate(c[0, c.bytesize / 2]) }
try("inflate empty") { Brotli.inflate("") }
try("inflate nil") { Brotli.inflate(nil) }
try("inflate Integer") { Brotli.inflate(3) }
try("inflate IO") { Brotli.inflate(StringIO.new(Brotli.deflate("from an IO"))) }
try("inflate trailing") { Brotli.inflate(Brotli.deflate("abc") + "rest") }
class Source
  def initialize(s) = @s = s
  def read = @s
end
try("inflate an object that reads") { Brotli.inflate(Source.new(Brotli.deflate("read me"))) }
try("large_window") { Brotli.inflate(Brotli.deflate(TEXT), large_window: true) == TEXT }
DICTIONARY = "a dictionary of words that will come up in the text to compress"
try("dictionary") do
  plain = Brotli.deflate("words that will come up in the text")
  c = Brotli.deflate("words that will come up in the text", dictionary: DICTIONARY)
  [c.bytesize < plain.bytesize, hex(c), Brotli.inflate(c, dictionary: DICTIONARY)]
end
try("no dictionary") { Brotli.inflate(Brotli.deflate("words that will come up in the text", dictionary: DICTIONARY)) == "words that will come up in the text" }
try("dictionary Integer") { Brotli.deflate("a", dictionary: 5) }

# streaming
try("compressor") do
  c = Brotli::Compressor.new
  out = c.process("Hello, ")
  out << c.flush
  out << c.process("World")
  before = c.finished?
  out << c.finish
  [before, c.finished?, c.finish, Brotli.inflate(out)]
end
try("compressor options") { c = Brotli::Compressor.new(quality: 1, mode: :text); s = c.process(TEXT) + c.finish; [s.bytesize, Brotli.inflate(s) == TEXT] }
try("compressor bad option") { Brotli::Compressor.new(quality: 99) }
try("compressor after finish") { c = Brotli::Compressor.new; c.finish; c.process("x") }
try("flush after finish") { c = Brotli::Compressor.new; c.finish; c.flush }
try("compressor nil") { Brotli::Compressor.new.process(nil) }
try("compressor allocate") { Brotli::Compressor.allocate.process("x") }
try("compressor in pieces") { c = Brotli::Compressor.new(quality: 4); out = +"".b; NOISE.each_char.each_slice(777) { |p| out << c.process(p.join) }; out << c.finish; Brotli.inflate(out) == NOISE }
try("compressor dictionary") { c = Brotli::Compressor.new(dictionary: DICTIONARY); s = c.process("words that will") + c.finish; [hex(s), Brotli.inflate(s, dictionary: DICTIONARY)] }
packed = Brotli.deflate(TEXT)
try("decompressor") { d = Brotli::Decompressor.new; [d.process(packed) == TEXT, d.finished?, d.is_finished, d.can_accept_more_data?, d.unused_data] }
try("decompressor by byte") { d = Brotli::Decompressor.new; out = +""; packed.each_byte { |b| out << d.process(b.chr) }; [out == TEXT, d.finished?] }
try("decompressor limit") do
  d = Brotli::Decompressor.new
  parts = [d.process(packed, output_buffer_limit: 100)]
  states = [d.can_accept_more_data, d.finished?]
  parts << d.process("", output_buffer_limit: 700) until d.finished?
  [states, parts.map(&:bytesize), parts.join == TEXT]
end
try("decompressor pending") { d = Brotli::Decompressor.new; d.process(packed, output_buffer_limit: 10); d.process("more") }
[0, -5, "x", 2.5].each { |l| try("limit #{l}") { Brotli::Decompressor.new.process(packed, output_buffer_limit: l).bytesize } }
try("decompressor unused") { d = Brotli::Decompressor.new; [d.process(Brotli.deflate("abc") + "tail"), d.unused_data, d.finished?] }
try("decompressor after the end") { d = Brotli::Decompressor.new; d.process(packed); [d.process(""), (d.process("x") rescue $!.message)] }
try("decompressor garbage") { Brotli::Decompressor.new.process("\xff\xff\xff\xff\xff".b) }
try("decompressor dictionary") { c = Brotli.deflate("words that will", dictionary: DICTIONARY); Brotli::Decompressor.new(dictionary: DICTIONARY).process(c) }
try("decompressor allocate") { Brotli::Decompressor.allocate.finished? }
try("decompressor arguments") { Brotli::Decompressor.new.process }

# Writer and Reader
try("writer") do
  io = StringIO.new("".b.dup)
  w = Brotli::Writer.new(io, quality: 5)
  n = w.write("Hello, ")
  w.flush
  w.write("Writer")
  r = w.close
  [n, w.closed?, r.equal?(io), io.closed?, Brotli.inflate(io.string)]
end
try("writer finish") { io = StringIO.new("".b.dup); w = Brotli::Writer.new(io, {quality: 2}, lgwin: 16); w.write(TEXT); w.finish; [io.closed?, Brotli.inflate(io.string) == TEXT] }
try("writer closed") { w = Brotli::Writer.new(StringIO.new("".b.dup)); w.close; w.close; w.write("x") }
try("writer nil") { Brotli::Writer.new(nil) }
try("writer options") { Brotli::Writer.new(StringIO.new("".b.dup), 5) }
try("writer Integer") { Brotli::Writer.new(StringIO.new("".b.dup)).write(5) }
def reader(data = TEXT, **opts) = Brotli::Reader.new(StringIO.new(Brotli.deflate(data)), **opts)
try("reader") { reader.read == TEXT }
try("reader by length") { r = reader("abcdefghij"); [r.read(3), r.read(0), r.eof?, r.read(100), r.read(1), r.read, r.eof?] }
try("reader outbuf") { r = reader("abcdef"); b = +"old"; x = r.read(4, b); [x.equal?(b), b, r.read(nil, b), b] }
try("reader readpartial") { r = reader("abcdef"); [r.readpartial(4), r.readpartial(10), (r.readpartial(1) rescue $!.class)] }
try("reader readpartial 0") { reader.readpartial(0) }
try("reader negative") { reader.read(-1) }
try("reader large") { r = reader(NOISE); out = +"".b; while (s = r.read(1000)); out << s; end; out == NOISE }
try("reader truncated") { Brotli::Reader.new(StringIO.new(packed[0, 20])).read }
try("reader close") { r = reader; [r.closed?, r.close.class, r.closed?, (r.read rescue [$!.class, $!.message])] }
try("reader nil") { Brotli::Reader.new(nil) }
try("reader dictionary") { Brotli::Reader.new(StringIO.new(Brotli.deflate("words that will", dictionary: DICTIONARY)), dictionary: DICTIONARY).read }
try("error") { [Brotli::Error.superclass, Brotli::Error.new("x").message] }
class LoggingCompressor < Brotli::Compressor
  attr_reader :seen
  def initialize(**opts)
    super(opts)
    @seen = 0
  end
  def process(s)
    @seen += s.bytesize
    super
  end
end
try("subclass") { c = LoggingCompressor.new(quality: 2); s = c.process("abc") + c.process("def") + c.finish; [c.seen, Brotli.inflate(s)] }
try("many") { (0...200).sum { |i| Brotli.inflate(Brotli.deflate("row #{i} " * 9, quality: 1)).bytesize } }
try("threads") { Array.new(4) { |i| Thread.new { Brotli.inflate(Brotli.deflate(TEXT + i.to_s))[-1] } }.map(&:value) }
