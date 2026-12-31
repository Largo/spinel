# Hash literals and interpolated Strings of compiled code: the order in which
# their parts run, what a part can do to the ones before it, and to_s of the
# program.

class Loud
  attr_reader :log
  def initialize(n, log = []) = (@n, @log = n, log)
  def to_s = (@log << :to_s; "<#{@n}>")
  def hash = (@log << :hash; @n.hash)
  def eql?(o) = (@log << :eql; o.is_a?(Loud) && @n == o.n)
  def n = @n
  def to_hash = (@log << :to_hash; { n: @n })
end
def step(log, x) = (log << x; x)

def pairs(a, b) = { x: a, "s" => b, y: a + b }
def keys(a, b) = { a => b, b => a, 3 => [a, b], nil => 1, 2.5 => 2, 3.0 => 3 }
def spreads(h, a) = { b: 1, **h, y: a, **h, **{ z: 9 } }
def nothing = {}
def short(x, y) = { x:, y: }
def ordered(l) = { step(l, :a) => step(l, 1), step(l, :b) => step(l, 2), c: step(l, 3) }
def objects(l) = { Loud.new(1, l) => 1, Loud.new(1, l) => 2, Loud.new(2, l) => 3 }.values
def strings(s) = { s => 1 }
def same(k) = { k => 1, k => 2 }
def nested(a) = { a:, h: { a => { b: [a, { c: a }] } } }
def spread_of(o) = { x: 1, **o }
def spread_nil = { x: 1, **nil }
def big(a) = { a: a, b: a, c: a, d: a, e: a, f: a, g: a, h: a, i: a, j: a, k: a, l: a, m: a, n: a, o: a, p: a, q: a, r: a }

60.times do |i|
  r = [pairs(i, 2), keys(i, 5), spreads({ q: i, y: 0 }, 7), nothing, short(i, :s), same(i), nested(i), big(i).sum { |_, v| v }]
  l = []
  r << ordered(l) << l
  l = []
  r << objects(l) << l
  l = []
  r << spread_of(Loud.new(i, l)) << l << spread_nil
  s = +"key"
  h = strings(s)
  s << "!"
  r << h << h.keys[0].frozen? << h.compare_by_identity.size
  p r if i % 20 == 0 || i == 59
end
p nothing.equal?(nothing), nothing.frozen?
begin
  spread_of(5)
rescue TypeError => e
  puts e.message
end

# interpolation
def text(a, b) = "a#{a}-#{b}!"
def symbol(a) = :"sym_#{a}"
def ivars = "#{@iv}#@iv#{}"
def grows(s) = "#{s}#{s << "x"}|#{s}"
def only(a) = "#{a}"
def deep(a) = "1#{"2#{"3#{a}"}#{a}"}4"
def words(a) = %W[a#{a} b #{a}c]
def shell(a) = "x\u00e9#{a}\n\0#{a}"
def many(a) = "#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}#{a}"
def rx(a, s) = s[/#{a}+/]
class Not; def to_s = 5; def inspect = "x"; end
class Raises; def to_s = raise(ArgumentError, "to_s"); end
class Sub < String; def to_s = "sub"; end
class Frozen; def to_s = "always"; end
60.times do |i|
  r = [text(i, nil), text(:a, 1.5), text(Loud.new(i), "\u00e9"), symbol(i), ivars, grows(+"q"), only(i), only("s"), deep(i),
       words(i), shell(i), many(i), rx("b", "abbbc"), only(Sub.new("own")), text(true, [1, { a: 2 }]), only(2**70), only(1..2)]
  s = "fresh"
  r << only(s).equal?(s) << only(s).frozen? << only(Frozen.new).frozen? << text(1, 2).encoding << only(5).encoding << only(:a).encoding
  r << only(Not.new)[/\A#<Not/] << (only(Raises.new) rescue $!.message)
  p r if i % 20 == 0 || i == 59
end
p [text("\xff".b, "a").encoding, only("\xff".b).encoding, (text("\u00e9", "\xff".b) rescue $!.class)]

# a to_s that changes what follows it
class Turns
  def to_s
    self.class.send(:define_method, :to_s) { "new" }
    Integer.class_eval { def to_s = "int" } if $turn
    "old"
  end
end
def turned(a, b) = "#{a}/#{a}/#{b}"
60.times { turned("x", 1) }
p turned(Turns.new, 7)
$turn = true
class Turns
  def to_s
    Integer.class_eval { def to_s(*) = "int" }
    "old"
  end
end
p turned(Turns.new, 7)
p turned(1, 2)
class Symbol; def to_s = "sym"; end
class NilClass; def to_s = "nil!"; end
class String; def to_s = "not asked"; end
p turned(:a, nil), turned("a", "b"), symbol(:q)

# leaving in the middle of a literal
def leaves
  i = 0
  out = []
  while i < 9
    i += 1
    out << "#{next if i == 2; i}#{i}"
    out << { a: (break if i == 7; i), b: [i, (next if i == 4; 0)] }
    out << :"s#{redone = i; next if i == 5; redone}"
  end
  out
end
def returns(x) = "#{return x if x > 1; x}!"
def rescued(x) = "a#{begin; Integer(x); rescue ArgumentError; "none"; end}b"
40.times { leaves; returns(1); returns(3); rescued("1"); rescued("z") }
p leaves, returns(1), returns(3), rescued("1"), rescued("z")
