# true, false and nil have no <=> of their own: Object's answers 0 for the
# value itself and nil for anything else. So equal elements never fail a
# sort, a min or a max, and true beside false still does. The ordering
# comparison knew this for a pair of nils only, and [false, false].min(1)
# raised "comparison of FalseClass with false failed".

def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue ArgumentError, FrozenError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

# a class with an order of its own beside them, compared as before
class Version
  include Comparable
  attr_reader :n
  def initialize(n); @n = n; end
  def <=>(o); o.is_a?(Version) ? @n <=> o.n : nil; end
  def inspect; "v#{@n}"; end
end

a = Array.new(3, false)
t("false min(1)") { a.min(1) }
t("false max(1)") { a.max(1) }
t("true min(1)") { [true, true].min(1) }
t("nil min(1)") { [nil].min(1) }
t("nil nil min(1)") { [nil, nil].min(1) }
t("nil nil max(2)") { [nil, nil].max(2) }
t("false min(5)") { a.min(5) }
t("true max(2)") { [true, true, true].max(2) }
t("min(0)") { [false, true].min(0) }
t("max(0)") { [true, false].max(0) }

t("false min") { [false, false].min }
t("false max") { [false, false].max }
t("true min") { [true, true].min }
t("true max") { [true, true].max }
t("nil min") { [nil, nil].min }
t("nil max") { [nil, nil].max }
t("false minmax") { [false, false].minmax }
t("true minmax") { [true, true].minmax }
t("nil minmax") { [nil, nil].minmax }
t("false sort") { [false, false].sort }
t("true sort") { [true, true, true].sort }
t("nil sort") { [nil, nil].sort }
t("one true sort") { [true].sort }
t("one false min") { [false].min }
t("one false max(1)") { [false].max(1) }
t("one nil sort") { [nil].sort }
t("one nil minmax") { [nil].minmax }
t("false sort!") { x = [false, false, false]; x.sort!; x }
t("true sort.reverse") { [true, true].sort.reverse }
t("frozen sort") { [false, false].freeze.sort }
t("frozen sort!") { [false, false].freeze.sort! }

# long enough for min(n) and max(n) to filter their buffer on the way
t("many false min(3)") { Array.new(40, false).min(3) }
t("many true max(3)") { Array.new(40, true).max(3) }
t("many nil max(3)") { Array.new(40).max(3) }
t("many false, one true") { (Array.new(39, false) + [true]).min(3) }

# pairs with no order keep CRuby's error
t("true false min") { [true, false].min }
t("true false max") { [true, false].max }
t("false true max") { [false, true].max }
t("true false minmax") { [true, false].minmax }
t("true false sort") { [true, false].sort }
t("false true sort") { [false, true].sort }
t("true false min(1)") { [true, false].min(1) }
t("false false true max(3)") { [false, false, true].max(3) }
t("nil false min") { [nil, false].min }
t("false nil max") { [false, nil].max }
t("nil false sort") { [nil, false].sort }
t("false nil max(2)") { [false, nil].max(2) }
t("nil 1 min") { [nil, 1].min }
t("1 nil max") { [1, nil].max }
t("1 nil sort") { [1, nil].sort }
t("nil 1 min(1)") { [nil, 1].min(1) }
t("true 1 min") { [true, 1].min }
t("1 true min") { [1, true].min }
t("false string sort") { [false, "a"].sort }
t("string false sort") { ["a", false].sort }
t("true symbol max") { [true, :a].max }
t("false float min(1)") { [false, 1.5].min(1) }
t("true version sort") { [true, Version.new(1)].sort }
t("version true sort") { [Version.new(1), true].sort }
t("mixed sort") { [false, 1, "a", nil, :s].sort }

# the kinds with an order of their own answer as before
t("symbol min") { [:a, :a].min }
t("symbol max") { [:a, :a].max }
t("symbol min(1)") { [:a, :a].min(1) }
t("symbol max(2)") { [:b, :a, :b].max(2) }
t("symbol sort") { [:b, :a, :a].sort }
t("integer min(2)") { [3, 1, 2, 1].min(2) }
t("float max(2)") { [3.5, 1.5, 3.5].max(2) }
t("string min(2)") { ["b", "a", "a"].min(2) }
t("version sort") { [Version.new(2), Version.new(1), Version.new(2)].sort }
t("version max(2)") { [Version.new(2), Version.new(1), Version.new(2)].max(2) }
t("symbol string sort") { [:a, "a"].sort }

# inside other arrays, and through an Enumerator
t("pairs sort") { [[false, 2], [false, 1]].sort }
t("pairs nil sort") { [[nil, 2], [nil, 1]].sort }
t("pairs true false") { [[true, 1], [false, 0]].sort }
t("pairs max") { [[false], [false]].max }
t("each min") { [false, false].each.min }
t("each max(2)") { [true, true].each.max(2) }
t("each sort") { [false, false].each.sort }
t("each minmax") { [nil, nil].each.minmax }
t("slices") { [false, false, true, true].each_slice(2).map { |x| x.min } }
t("map minmax") { [[nil, nil], [true, true], [false, false]].map { |x| x.minmax } }
t("hash values min") { {a: false, b: false}.values.min }
t("hash sort") { {a: false, b: false}.sort }

# an instance variable, an attr_accessor, a global and a captured local
class Flags
  attr_accessor :items
  def initialize(items)
    @items = items
    @own = items.dup
  end
  def own_min; @own.min; end
  def own_max1; @own.max(1); end
  def own_sort; @own.sort; end
  def own_minmax; @own.minmax; end
end

fl = Flags.new([false, false])
t("ivar min") { fl.own_min }
t("ivar max(1)") { fl.own_max1 }
t("ivar sort") { fl.own_sort }
t("ivar minmax") { fl.own_minmax }
t("attr min") { fl.items.min }
t("attr max") { fl.items.max }
t("attr min(2)") { fl.items.min(2) }
t("attr max(5)") { fl.items.max(5) }
t("attr sort") { fl.items.sort }
t("attr sort!") { fl.items.sort!; fl.items }
t("attr minmax") { fl.items.minmax }

$flags = [true, true, true]
t("global min") { $flags.min }
t("global max(2)") { $flags.max(2) }
t("global sort") { $flags.sort }
t("global minmax") { $flags.minmax }

nils = [nil, nil, nil]
of_nils = -> { [nils.min, nils.max, nils.min(2), nils.max(1), nils.sort, nils.minmax] }
t("captured nil") { of_nils.call }
trues = [true, true]
of_trues = -> { [trues.min, trues.max, trues.min(2), trues.max(1), trues.sort, trues.minmax] }
t("captured true") { of_trues.call }

# typed arrays left with nils only
ints = [1, nil, nil]
ints.delete(1)
t("integer nils min") { ints.min }
t("integer nils max") { ints.max }
t("integer nils sort") { ints.sort }
t("integer nils minmax") { ints.minmax }
t("integer nils min(1)") { ints.min(1) }
t("integer nils max(2)") { ints.max(2) }
floats = [1.5, nil, nil]
floats.delete(1.5)
t("float nils min") { floats.min }
t("float nils sort") { floats.sort }
t("float nils max(2)") { floats.max(2) }
strs = ["a", nil, nil]
strs.delete("a")
t("string nils min") { strs.min }
t("string nils sort") { strs.sort }
t("string nils max(2)") { strs.max(2) }

# the value unused
[false, false].sort
[true, true].min
[nil, nil].max(1)
[false, false].minmax
puts "done"
