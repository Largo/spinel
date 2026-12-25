# frozen_string_literal: true
require_relative 'inline_accessors'

class InlinePlain
  def inspect = "#<plain>"
end
class InlineIndex
  def initialize(n)
    @n = n
  end

  def to_int = @n
end
# a builtin the program reopens: its class is one of the program's
class Symbol
  def inline_twice = "#{self}#{self}"
end

def attempt
  yield
rescue TypeError, RangeError => e
  "#{e.class}: #{e.message}"
end
def refused
  yield
rescue TypeError, RangeError => e
  e.class
end

# ---- Integers, and what is converted to one ----
[0, 1, -7, 2**31 - 1, 2**31, -(2**31), -(2**31) - 1, 2**32 - 1, 2**32, 2**62 - 1, 2**62, -(2**62), -(2**62) - 1,
 2**63 - 1, 2**63, -(2**63), -(2**63) - 1, 2**64 - 1, 2**64].each do |n|
  p [n, attempt { CextInline.to_long(n) }, attempt { CextInline.to_int(n) }, attempt { CextInline.to_uint(n) },
     attempt { CextInline.to_ll(n) }]
  p [attempt { CextInline.to_ulong(n) }, attempt { CextInline.to_ull(n) }, attempt { CextInline.to_size(n) }]
end
[-1.9, 1e10, 1e19, -1e10, 1e30, nil, true, "3", :three, [1], InlineIndex.new(12), InlineIndex.new(2**40)].each do |v|
  p [refused { CextInline.to_long(v) }, refused { CextInline.to_int(v) }, refused { CextInline.to_uint(v) },
     refused { CextInline.to_ll(v) }]
  p [refused { CextInline.to_ulong(v) }, refused { CextInline.to_ull(v) }, refused { CextInline.to_size(v) }]
end
[0, 1, -1, 9, -9, 123_456_789, -123_456_789, 2**62 - 1, -(2**62)].each { |n| p CextInline.fix(n) }
p CextInline.limits

# ---- Floats: a flonum, a Float out of its range, and the rest ----
[0.0, -0.0, 1.5, -2.25, 1e77, 1e78, 1e-77, 1e-78, -1e300, 1e-300, Float::INFINITY, Float::MAX, Float::MIN].each do |f|
  p [CextInline.to_dbl(f), 1 / CextInline.to_dbl(f), CextInline.add_dbl(f, 1), CextInline.add_dbl(0.5, f)]
end
p CextInline.to_dbl(Float::NAN).nan?
p [7, -7, 2**53, 2**62, -(2**70), 1r / 4].map { |n| CextInline.to_dbl(n) }
[nil, true, "1.5", :f, [1.5]].each { |v| p refused { CextInline.to_dbl(v) } }

# ---- Strings ----
count = 3
["", "a", "caf\u00e9 \u65e5\u672c", +"mutable", "z" * 70_000, "a\0b\0c", "\0\0\0".b, "\xff\xfe".b, "interp-#{count}",
 12_345.to_s, :symbol.to_s, "slice of a longer string"[6, 9], "tail".dup << "\0" << "end", nil.to_s].each do |s|
  p [s.bytesize, CextInline.str_stat(s)]
end
grown = +"grow"
p CextInline.str_grow(grown), grown, CextInline.str_stat(grown)
appended = +""
40.times do |i|
  appended << "chunk#{i}"
  raise "length #{i}" unless CextInline.str_stat(appended)[0] == appended.bytesize
end
p CextInline.str_stat(appended)
appended.clear
p CextInline.str_stat(appended), CextInline.str_made(0), CextInline.str_made(5)
[nil, 7, :sym, ["s"], InlinePlain.new].each { |v| p attempt { CextInline.str_stat(v) } }

# ---- Arrays ----
p CextInline.ary_stat([]), CextInline.ary_stat([1, 2, 3]), CextInline.ary_stat([1, 2.5, nil, true, false, :sym])
p CextInline.ary_stat([2**62 - 1, -(2**62), 2**62, 2**70]), CextInline.ary_stat([0.0, -0.0, 1e78, 1e300])
p CextInline.ary_stat(["s", [1, [2]], {k: 1}, InlinePlain.new, 1..2])
p CextInline.ary_sum([1, 2, 2**40, -5]), CextInline.ary_sum([2**62, 1.9, InlineIndex.new(3)])
p attempt { CextInline.ary_sum([1, nil]) }, attempt { CextInline.ary_sum([2**70]) }
pushed = [1, "two"]
100.times { |i| pushed << (i.even? ? i : i.to_s) }
p CextInline.ary_stat(pushed)[0], CextInline.ary_stat(pushed)[1][-3, 3]
pushed.clear
p CextInline.ary_stat(pushed)
[nil, "s", {a: 1}, InlinePlain.new].each { |v| p attempt { CextInline.ary_stat(v) } }
2.times do |i|
  p CextInline.ary_held([+"kept #{i}", [i, "inner #{i}"], :rest]), CextInline.ary_held([{"key #{i}" => [i]}, 2**70 + i])
end

# ---- rb_type, Check_Type, CLASS_OF ----
counter = CextInline::Counter.new
child = CextInline::Child.new
other = CextInline::Other.new
[nil, true, false, 7, 2**62, 2**70, 1.5, 1e300, :sym, "text", [], [1, "a"], {}, {a: 1}, InlinePlain.new, InlinePlain,
 Comparable, counter, 1..2].each { |v| p [v.class, CextInline.type_of(v)] }
[7, 2**70, 1.5, "s", [1, "a"], {"a" => 1}, :sym, nil, true, false].each do |exemplar|
  type = CextInline.type_of(exemplar)[0]
  p [7, 2**62, 1.5, 1e300, "s", [1, "a"], {"a" => 1}, :sym, nil, true, false, counter].map { |v| attempt { CextInline.check(v, type) } }
end
# each twice: an immediate's second answer is the remembered one
2.times do
  [1, 2**62, 1.5, 1e300, :sym, nil, true, "s", [1], counter].each { |v| p CextInline.class_of(v) }
  GC.start
end
p :sym.inline_twice

# ---- TypedData ----
p CextInline.counter_value(counter), CextInline.counter_value(child), CextInline.other_value(other)
counter.bump(41)
child.bump(2**40).bump(-1)
p CextInline.data_facts(counter), CextInline.data_facts(child), CextInline.data_facts(other)
[counter, child, other, nil, 7, 2**70, 1.5, :sym, "s", [counter], InlinePlain.new, CextInline::Counter].each do |v|
  p [refused { CextInline.counter_value(v) }, refused { CextInline.other_value(v) }]
end
many = Array.new(20) { |i| i.even? ? CextInline::Counter.new.bump(i) : CextInline::Other.new }
p many.each_with_index.sum { |object, i| i.even? ? CextInline.counter_value(object) : CextInline.other_value(object) }
