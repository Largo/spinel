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
