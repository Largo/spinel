# inject and reduce with a block that answers another kind than the start
# value: the accumulator holds the start value first and the block's answer
# after it. A Hash, an Array, a Range or a Symbol to start with had a slot of
# its own kind only, and the program did not build (a String gave nil).
def s2(x) = x.to_s
def tr
  yield
rescue NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

[[3, 4], [1.5, 2.5, 3.5], ["x", 3], []].each do |v|
  p v.inject({ a: 1 }) { |h, x| h.to_a }
  p v.inject({ a: 1 }) { |h, x| h.is_a?(Hash) ? h.size : h + 7 }
  p v.inject({ "a" => 1 }) { |h, x| h.is_a?(Hash) ? h.keys : h + [x] }
  p v.inject([]) { |a, x| [x] }
  p v.inject([1]) { |a, x| a.map(&:to_s) }
  p v.inject(["a"]) { |a, x| a.map(&:hash).map { 8 } }
  p v.inject([]) { |a, x| a.to_s }
  p v.inject("a") { |s, x| s.to_sym }
  p v.inject(:a) { |s, x| s2(s) + s2(x) }
  p v.inject(1..2) { |r, x| r.to_a }
end
def ints = [3, 4].inject([]) { |a, x| (a.is_a?(Array) ? a.size : 8) + x }
def floats = [3.5, 4.5].inject([]) { |a, x| [x] }
def syms = [3, 4].reduce(:b) { |s, x| [s, x] }
def range = [3, 4].reduce(1..9) { |r, x| r.is_a?(Range) ? r.first(x) : r.last }
tr { p ints }
def firsts(v) = v.inject([1, 2]) { |a, x| a.first ? a.first : a }
tr { p firsts([3]) }
tr { p firsts([3, 4]) }
p floats, syms, range

# (1..3), a Hash and an Enumerator take the same rule
p (1..3).inject([]) { |a, x| x }
p (1..3).inject({}) { |h, x| [h, x] }
p({ a: 1, b: 2 }.inject([]) { |a, (k, v)| k })
p [5, 6].each_with_index.inject([]) { |a, (x, i)| x * i }
p [5, 6].each_with_index.inject({}) { |a, (x, i)| [a, i] }

# the kinds that keep their own slot
p [3, 4].inject([1]) { |a, x| a << x }
p [3, 4].inject([1]) { |a, x| a + [x.to_s] }
p [3, 4].inject({}) { |h, x| h.merge(x => x.to_s) }
p [3, 4].inject({ a: 1 }) { |h, x| h.merge("b" => x) }
p [3, 4].inject(1..2) { |r, x| r.first..x }
p [3, 4].inject("a") { |s, x| s + x.to_s }
