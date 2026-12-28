# gem: xxhash 0.7.0
require "xxhash"
require "stringio"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

SIZES = [0, 1, 3, 4, 5, 8, 15, 16, 17, 31, 32, 33, 63, 64, 100, 1024, 5000]
DATA = Array.new(5000) { |i| (i * 7 + i / 256) & 255 }.pack("C*")
SIZES.each do |n|
  try("one shot #{n}") { d = DATA[0, n]; [XXhash.xxh32(d), XXhash.xxh64(d), XXhash.xxh32(d, 12345), XXhash.xxh64(d, 12345)] }
end
try("the gem's vectors") { [XXhash.xxh32("test", 123), XXhash.xxh64("test", 123)] == [2758658570, 3134990500624303823] }
[0, 1, 2**31 - 1, 2**31, 2**32 - 1, 2**32, 2**32 + 5].each { |seed| try("seed #{seed}") { [XXhash.xxh32("abc", seed), XXhash.xxh64("abc", seed)] } }
try("negative seed") { [XXhash.xxh32("abc", -1), XXhash.xxh64("abc", -1)] }
try("huge seed") { XXhash.xxh32("abc", 2**64) }
try("seed string") { XXhash.xxh32("abc", "77") == XXhash.xxh32("abc", 77) }
try("seed nil") { XXhash.xxh64("abc", nil) == XXhash.xxh64("abc") }
try("symbol, number and nil") { [XXhash.xxh32(:abc), XXhash.xxh32(123), XXhash.xxh64(nil), XXhash.xxh64([1, 2])] }
try("utf8") { [XXhash.xxh32("gr\u00fc\u00dfe"), XXhash.xxh64("gr\u00fc\u00dfe"), XXhash.xxh64("gr\u00fc\u00dfe".b)] }
try("nul bytes") { XXhash.xxh32("a\0b") == XXhash.xxh32("a") }

File.binwrite("data.bin", DATA * 8)
try("file") { [XXhash.xxh32_file("data.bin"), XXhash.xxh64_file("data.bin"), XXhash.xxh32_file("data.bin") == XXhash.xxh32(DATA * 8), XXhash.xxh64_file("data.bin", 9) == XXhash.xxh64(DATA * 8, 9)] }
File.write("empty.bin", "")
try("empty file") { [XXhash.xxh32_file("empty.bin"), XXhash.xxh64_file("empty.bin")] }
try("missing file") { XXhash.xxh32_file("no/such/file") }
try("missing file 64") { XXhash.xxh64_file("no/such/file") }
begin
  XXhash.xxh64_file("nowhere")
rescue Errno::ENOENT => e
  puts "rescued #{e.class} #{e.errno} #{e.is_a?(SystemCallError)}"
end

try("stream") { [XXhash.xxh32_stream(StringIO.new(DATA)), XXhash.xxh64_stream(StringIO.new(DATA))] }
[1, 7, 32, 4096, 100_000].each do |chunk|
  try("stream by #{chunk}") { d = DATA[0, 700]; XXhash.xxh32_stream(StringIO.new(d), 3, chunk) == XXhash.xxh32(d, 3) && XXhash.xxh64_stream(StringIO.new(d), 3, chunk) == XXhash.xxh64(d, 3) }
end
try("stream of a File") { File.open("data.bin", "rb") { |f| XXhash.xxh64_stream(f, 0, 1000) } == XXhash.xxh64_file("data.bin") }
try("stream of a String") { XXhash.xxh32_stream("test") }
try("stream 64 of nil") { XXhash.xxh64_stream(nil) }

[XXhash::XXhashInternal::StreamingHash32, XXhash::XXhashInternal::StreamingHash64].each do |klass|
  try("#{klass} streaming") do
    h = klass.new(5)
    before = h.digest
    r = h.update("te")
    h.update("st")
    whole = h.digest
    again = h.digest
    s = h.reset
    [before, r, whole, again == whole, s, h.digest == before]
  end
  try("#{klass} seed") { klass.new("x") }
  try("#{klass} no seed") { klass.new }
  try("#{klass} allocate") { klass.allocate }
  try("#{klass} many") { Array.new(50) { |i| h = klass.new(i); h.update("k" * i); h }.map(&:digest).sum }
end

try("Digest::XXHash32") do
  h = Digest::XXHash32.new(2)
  h.update("te")
  h.update("st")
  [h.digest, h.digest == XXhash.xxh32("test", 2), h.digest_length, h.digest("more") == XXhash.xxh32("testmore", 2)]
end
try("Digest::XXHash64") do
  h = Digest::XXHash64.new
  h.update("test")
  a = h.digest!
  b = h.digest
  h.update("test")
  h.reset
  [a, a == XXhash.xxh64("test"), b == XXhash.xxh64(""), h.digest == b, h.digest!("test") == a, h.digest_length]
end
try("Digest::XXHash") { [Digest::XXHash.new(32).digest, Digest::XXHash.new("64", "4").digest] }
try("Digest::XXHash bits") { Digest::XXHash.new(128) }
try("ancestors") { [Digest::XXHash64.superclass, Digest::XXHash.superclass, Digest::XXHash32.new.is_a?(Digest::Class)] }
class Checksum < Digest::XXHash64
  def initialize = super(42)
  def add(*parts) = parts.each { |p| update(p) }.then { self }
end
try("subclass") { Checksum.new.add("a", "b", :c).digest == XXhash.xxh64("abc", 42) }
try("as Hash keys") { %w[a b c a].group_by { |s| XXhash.xxh64(s) % 8 } }
