# gem: murmurhash3 0.1.7
require "murmurhash3"

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

V32 = MurmurHash3::V32
V128 = MurmurHash3::V128
try("modules") { [V32, V128, V32.class, MurmurHash3::VERSION] }
DATA = Array.new(300) { |i| (i * 13 + 5) & 255 }.pack("C*")
[0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33, 100, 300].each do |n|
  d = DATA[0, n]
  try("32 of #{n}") { [V32.str_hash(d), V32.str_hexdigest(d), V32.str_digest(d), V32.str_base64digest(d), V32.str_hash(d, 77)] }
  try("128 of #{n}") { [V128.str_hash(d), V128.str_hexdigest(d), V128.str_digest(d).bytes, V128.str_base64digest(d), V128.str_hexdigest(d, 77)] }
end
try("the gem's vectors") { [V32.str_hash("asdfqwer", 0), V32.str_hash("asdf", 1), V128.str_hexdigest("asdfqwerzxcvyui")] }
try("encodings") { [V32.str_digest("a").encoding, V32.str_hexdigest("a").encoding, V128.str_base64digest("a").encoding] }
try("utf8") { [V32.str_hash("gr\u00fc\u00dfe"), V128.str_hexdigest("\u65e5\u672c")] }
[0, 1, 717, 2**31, 2**32 - 1].each do |i|
  try("int32 #{i}") { [V32.int32_hash(i), V32.int32_hash(i, 3), V128.int32_hash(i), V128.int32_hash(i, 3), V32.fmix(i)] }
  try("int32 of the string #{i}") { V32.int32_hash(i) == V32.str_hash([i].pack("L")) }
end
[0, 1, 2**32, 2**63, 2**64 - 1].each do |i|
  try("int64 #{i}") { [V32.int64_hash(i), V32.int64_hash(i, 3), V128.int64_hash(i), V128.int64_hash(i, 3), V128.fmix(i)] }
  try("int64 of the string #{i}") { V128.int64_hash(i) == V128.str_hash([i].pack("Q")) }
end
try("int32 too big") { V32.int32_hash(2**32) }
try("int32 bignum") { V32.int32_hash(2**70) }
try("int64 too big") { V32.int64_hash(2**64) }
try("negative int32") { V32.int32_hash(-1) == V32.int32_hash(2**32 - 1) }
try("negative int64") { V128.int64_hash(-1) == V128.int64_hash(2**64 - 1) }
try("float") { V32.int32_hash(3.99) == V32.int32_hash(3) }
try("seed") { [0, 1, 2**32 - 1].map { |s| V32.str_hash("abc", s) } }
try("seed too big") { V32.str_hash("abc", 2**32) }
try("seed nil") { V32.str_hash("abc", nil) }
try("no arguments") { V32.str_hash }
try("three arguments") { V128.str_hash("a", 1, 2) }
try("int32 no arguments") { V32.int32_hash }
try("int64 three arguments") { V128.int64_hash(1, 2, 3) }
try("fmix no arguments") { V32.fmix }
try("nil") { V32.str_hash(nil) }
try("symbol") { V128.str_digest(:abc) }
try("int of a string") { V32.int32_hash("1") }
class Path
  def initialize(s) = @s = s
  def to_str = @s
end
try("to_str") { V32.str_hash(Path.new("abc")) == V32.str_hash("abc") }
try("the names of the instance methods") { V32.instance_methods.sort }
class Bloom
  include MurmurHash3::V128
  def initialize(bits) = (@bits = bits; @set = {})
  def slots(key) = murmur3_128_str_hash(key).map { |h| h % @bits }
  def add(key) = slots(key).each { |s| @set[s] = true }
  def include?(key) = slots(key).all? { |s| @set[s] }
end
try("in a class") { b = Bloom.new(1024); %w[a b c].each { |k| b.add(k) }; [b.include?("a"), b.include?("z"), b.slots("a")] }
try("the methods of the native module") { MurmurHash3::Native32.murmur3_32_str_hash("abc") == V32.str_hash("abc") }
try("many") { (0...2000).sum { |i| V32.str_hash("key#{i}") } }
