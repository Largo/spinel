# An object whose class has no <=> takes Object's: 0 for an operand that is
# == (the object itself included), nil for any other. So the same object
# twice, or two equal Hashes, Ranges or Regexps, sort and have a min and a
# max, and a pair that is not equal keeps CRuby's ArgumentError. In a
# program where no class defines <=>, as here, nothing asked the object at
# all, and [o, o].min raised "comparison of Item with Item failed".

def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue ArgumentError, NoMethodError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

class Item
  attr_reader :n
  def initialize(n); @n = n; end
  def inspect; "#<Item #{@n}>"; end
end

# equal to anything, and counts how often it is asked
class Same
  def ==(o); $asked += 1; true; end
  def inspect; "#<Same>"; end
end

class Blank < BasicObject
end

Pair = Struct.new(:a)

$asked = 0
o = Item.new(1)
t("object min") { [o, o].min }
t("object max") { [o, o].max }
t("object sort") { [o, o, o].sort }
t("object min(1)") { [o, o].min(1) }
t("object max(2)") { [o, o].max(2) }
t("object minmax") { [o, o].minmax }
t("objects sort") { [o, Item.new(2)].sort }
t("objects min") { [o, Item.new(2)].min }
t("objects max(1)") { [o, Item.new(2)].max(1) }
t("objects minmax") { [o, Item.new(2)].minmax }
t("object integer sort") { [o, 1].sort }
t("integer object sort") { [1, o].sort }
t("object nil sort") { [o, nil].sort }
t("nil object sort") { [nil, o].sort }
t("object string max") { [o, "a"].max }
t("string object max") { ["a", o].max }
t("object false min(1)") { [o, false].min(1) }

s = Same.new
t("== sort") { [s, Same.new].sort }
t("== min") { [s, Same.new].min }
t("== max(1)") { [s, Same.new].max(1) }
t("== integer sort") { [s, 1].sort }
t("integer == sort") { [1, s].sort }
t("== false sort") { [s, false].sort }
t("false == sort") { [false, s].sort }
t("nil == min") { [nil, s].min }
t("== nil min") { [s, nil].min }
t("string == max") { ["a", s].max }
t("symbol == max") { [:a, s].max }
t("== asked") { $asked }

b = Blank.new
t("blank sort") { [b, b].sort.size }
t("blank max") { [b, b].max.nil? }

t("struct twice") { x = Pair.new(1); [x, x].max }
t("struct equal") { [Pair.new(1), Pair.new(1)].sort }
t("struct pair") { [[Pair.new(1), 2], [Pair.new(1), 1]].sort }

h = {a: 1}
t("hash twice") { [h, h].min }
t("hash equal sort") { [{a: 1}, {a: 1}].sort }
t("hash equal max(1)") { [{a: 1}, {a: 1}].max(1) }
t("hash other sort") { [{a: 1}, {a: 2}].sort }
t("hash string keys") { [{"a" => 1}, {"a" => 1}].max }
t("hash other keys") { [{"a" => 1}, {a: 1}].max }
t("hash integer") { [{a: 1}, 1].max }
t("integer hash") { [1, {a: 1}].max }
t("hash nil") { [{a: 1}, nil].max }
t("hash array") { [{a: 1}, [1]].max }
t("array hash") { [[1], {a: 1}].max }
t("hash pairs") { [[{a: 1}, 2], [{a: 1}, 1]].sort }

t("range twice") { r = (1..2); [r, r].max }
t("range equal sort") { [(1..2), (1..2)].sort }
t("range equal min(2)") { [(1..2), (1..2)].min(2) }
t("range other") { [(1..2), (1..3)].max }
t("range exclusive") { [(1..2), (1...2)].max }
t("string range") { [("a".."b"), ("a".."b")].sort }
t("float range") { [(1.0..2.0), (1.0..2.0)].sort }
t("float integer range") { [(1.0..2.0), (1..2)].sort }
t("range integer") { [(1..2), 1].sort }
t("range pairs") { [[(1..2), 2], [(1..2), 1]].sort }

t("proc twice") { pr = proc { 1 }; [pr, pr].max.call }
t("procs") { [proc { 1 }, proc { 2 }].max }
t("lambda twice") { l = -> { 2 }; [l, l].sort.size }
t("regexp equal") { [/a/, /a/].sort }
t("regexp other") { [/a/, /b/].sort }
t("regexp options") { [/a/, /a/i].sort }
t("exception twice") { x = RuntimeError.new("a"); [x, x].sort.size }
t("exceptions") { [RuntimeError.new("a"), RuntimeError.new("b")].sort.size }
t("exception equal") { [RuntimeError.new("a"), RuntimeError.new("a")].sort.size }
t("plain twice") { x = Object.new; [x, x].sort.size }
t("plains") { [Object.new, Object.new].sort.size }
t("method twice") { m = 1.method(:+); [m, m].max.class }

# true, false and nil in the same program
t("false min(1)") { Array.new(3, false).min(1) }
t("true max(2)") { [true, true].max(2) }
t("nil sort") { [nil, nil].sort }
t("false minmax") { [false, false].minmax }
t("true false sort") { [true, false].sort }
t("false nil min") { [false, nil].min }

# a class with a <=> of its own that finds no order still fails
t("complex twice") { c = Complex(1, 2); [c, c].sort }
t("nan twice") { n = Float::NAN; [n, n].sort }
t("classes") { [Integer, String].sort }
t("class twice") { [Integer, Integer].sort }
t("symbol string") { [:a, "a"].sort }
t("integer string") { [1, "a"].sort }
t("time twice") { tm = Time.at(0); [tm, tm].max == tm }
t("time integer") { [Time.at(0), 1].max }
t("array twice") { x = [1, :a]; [x, x].max }
t("array symbol integer") { [[:a], [1]].max }

# held in an instance variable, a global and a captured local
class Shelf
  attr_accessor :items
  def initialize(items)
    @items = items
  end
  def low; @items.min; end
  def top(n); @items.max(n); end
  def ordered; @items.sort; end
end

sh = Shelf.new([o, o])
t("ivar min") { sh.low }
t("ivar max(2)") { sh.top(2) }
t("ivar sort") { sh.ordered }
t("attr minmax") { sh.items.minmax }
sh.items = [{a: 1}, {a: 1}]
t("ivar hash min") { sh.low }
t("attr hash sort") { sh.items.sort }
$shelf = [(1..2), (1..2)]
t("global max") { $shelf.max }
t("global sort") { $shelf.sort }
held = [o, o, o]
pick = -> { [held.min, held.max(1), held.sort.size] }
t("captured") { pick.call }
