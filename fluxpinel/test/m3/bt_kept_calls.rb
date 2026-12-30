# The backtrace of a call that fx_kept_call answers (src/kept.c), warm and
# cold: a method that raises or runs program code is in it, as in CRuby.
# (the frames of the program below the call are left out, and the class in a label)
def t
  yield
rescue => e
  puts e.class
  e.backtrace.each do |l|
    l = l.sub(/\A.*:(\d+):in ['`]/, '\1:').sub(/(?:\w+[#.])?([^ #.]+)'\z/, '\1')
    break if l == "5:t"
    puts "  " + l
  end
end

class Bad
  def hash = raise("hash")
  def ==(_) = raise("==")
  def to_str = raise("to_str")
  def to_s = raise("to_s")
  def <=>(_) = raise("<=>")
end
bad = Bad.new
3.times do
  t { "a".dup.freeze.concat("b") }
  t { [1].freeze.pop }
  t { [1].freeze.clear }
  t { { a: 1 }.fetch(:b) }
  t { { a: 1 }.fetch(bad) }
  t { a = [bad]; a.hash }
  t { "a".start_with?(bad) }
  t { "a".tr(bad, "b") }
  t { "é"["\xff".b] }
  t { "ab".center("x") }
  t { 300.chr }
  t { [3, nil].inject(:+) }
  t { ["a"].map(&:nope) }
  t { [3, 1].each { raise "each" } }
  t { [3, 1].map { raise "map" } }
  t { [3, 1].each_slice(1) { raise "each_slice" } }
  t { [3, 1].inject { raise "inject" } }
  t { { a: 1 }.each { raise "each" } }
  t { { a: 1 }.map { raise "map" } }
  t { { a: 1 }.transform_values { raise "transform_values" } }
  t { { a: 1 }.fetch(:b) { raise "fetch" } }
  t { { a: 1 }.merge({ a: 2 }) { raise "merge" } }
  t { (1..3).each { raise "each" } }
  t { (1..3).map { raise "map" } }
  t { (1..3).step(2) { raise "step" } }
  t { 1.upto(3) { raise "upto" } }
end

# a block of a builtin method: Enumerable's methods have the each of the class above them
def deep = raise("x")
a = [3, 1]
h = { a: 1 }
2.times do
  t { a.each { deep } }
  t { a.each_with_index { deep } }
  t { a.map { deep } }
  t { a.flat_map { deep } }
  t { a.select { deep } }
  t { a.reject { deep } }
  t { a.filter_map { deep } }
  t { a.find { deep } }
  t { a.any? { deep } }
  t { a.all? { deep } }
  t { a.inject { deep } }
  t { a.each_with_object([]) { deep } }
  t { (1..2).each { deep } }
  t { (1..2).map { deep } }
  t { (1..2).inject(1) { deep } }
  t { h.each { deep } }
  t { h.each_pair { deep } }
  t { h.map { |k, v| deep } }
  t { h.find { deep } }
  t { h.any? { deep } }
  t { h.each_with_index { deep } }
  t { 1.upto(3) { deep } }
  t { 3.downto(1) { deep } }
  t { h.delete(:b) { deep } }
  t { {}.freeze.delete(:a) }
end

# two Strings that do not go together, after calls of the same names on ones that do
def join(a, b)
  t { a + b }
  t { a.dup << b }
end
def search(a, b)
  t { a.include?(b) }
  t { a.start_with?(b) }
  t { a.end_with?(b) }
end
latin = "é".encode("ISO-8859-1")
2.times do
  [["é", "é"], ["é", "a".b], ["a", "\xff".b], [latin, "é"], ["\xff".b, latin], [latin, latin]].each { |a, b| join(a, b); search(a, b) }
  join("é", "\xff".b)
end
p "é" + "a".b, ("a" + "\xff".b).encoding.name, "a\xff".b.include?("a"), "aé".start_with?("a".b)
