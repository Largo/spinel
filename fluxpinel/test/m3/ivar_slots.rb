# The ivars of an object when its class learns how many its instances use:
# instances with more or fewer than the ones before them, slots written in
# another order, removed ones, copies, Marshal, and the collector between.

class Bag
  def initialize(names) = names.each { |n| instance_variable_set(:"@#{n}", n) }
  def [](n) = instance_variable_get(:"@#{n}")
  def []=(n, v)
    instance_variable_set(:"@#{n}", v)
  end
end

def names(o) = o.instance_variables.map { |n| n.to_s[1..] }.join(" ")

# the first instances are small, later ones larger, and small ones again
sizes = [0, 1, 3, 4, 2, 9, 24, 5, 36, 37, 38, 39, 70, 200, 1, 0]
bags = sizes.map { |n| Bag.new((0...n).map { |i| "v#{i}" }) }
GC.start
bags.zip(sizes) do |b, n|
  puts "#{n}: #{b.instance_variables.size} #{(0...n).all? { |i| b["v#{i}"] == "v#{i}" }} #{b["v#{n}"].inspect}"
end

# each object grows one ivar at a time, with garbage between
grow = Array.new(12) { Bag.new([]) }
90.times do |i|
  grow.each_with_index { |b, j| b["w#{i}"] = "#{j}:#{i}" * 3 if i < (j + 1) * 7 }
  Array.new(50) { "garbage #{i}" }
end
GC.start
grow.each_with_index do |b, j|
  puts "#{b.instance_variables.size} #{b["w0"]} #{b["w#{j * 7}"]} #{b["w#{j * 7 + 7}"].inspect}"
end

# a class that knows 24 names whose instances use 5 of them
class Wide
  24.times { |i| attr_accessor :"a#{i}" }
  def initialize(from, n) = n.times { |i| public_send(:"a#{from + i}=", from + i) }
end
Wide.new(0, 24)
wide = Array.new(60) { |i| Wide.new(i % 20, 5) }
puts wide.map { |w| w.instance_variables.size }.tally.to_a.inspect
puts names(wide[7]), wide[19].a23, wide[19].a0.inspect

# the order of the writes, whatever the slots
class Ord; end
def ord(*ns) = ns.each_with_object(Ord.new) { |n, o| o.instance_variable_set(:"@#{n}", n) }
ord(:a, :b, :c, :d)
o = ord(:c, :a, :e, :b)
puts names(o), names(ord(:d)), names(ord(:d, :a)), names(ord(:a, :c)), names(ord(:a, :c, :b))
puts names(o.dup), names(o.clone), names(Marshal.load(Marshal.dump(o)))
puts o.inspect.sub(/0x\h+/, "0x")
o.remove_instance_variable(:@a)
puts names(o), o.instance_variable_defined?(:@a), o.instance_variable_get(:@a).inspect
o.instance_variable_set(:@a, 1)
puts names(o)
%i[@c @e @b @a].each { |n| o.remove_instance_variable(n) }
p o.instance_variables
o.instance_variable_set(:@b, 1)
o.instance_variable_set(:@d, 1)
puts names(o)
begin
  o.remove_instance_variable(:@a)
rescue NameError => e
  puts e.message.sub(/0x\h+/, "0x")
end

# all of 60 ivars backwards, half of them removed
names60 = (0...60).map { |i| :"@z#{i}" }
x = Ord.new
names60.each { |n| x.instance_variable_set(n, n.to_s) }
y = Ord.new
names60.reverse_each { |n| y.instance_variable_set(n, n.to_s) }
p y.instance_variables == names60.reverse, x.instance_variables == names60
names60.each_with_index { |n, i| y.remove_instance_variable(n) if i.even? }
z = y.clone
GC.start
p z.instance_variables == names60.reverse.reject { |n| n[2..].to_i.even? }
p z.instance_variables.all? { |n| z.instance_variable_get(n) == n.to_s }
z.instance_variable_set(:@z0, :new)
p z.instance_variables.last, y.instance_variable_defined?(:@z0)

# a copy has its own slots; a frozen object keeps its ivars
big = Bag.new((0...50).map { |i| "v#{i}" })
copy = big.dup
copy["v0"] = 1
copy["v49"] = 2
p big["v0"], big["v49"], copy["v0"], copy["v49"], copy["v25"]
big.freeze
%w[v0 v49 new].each { |n| begin; big[n] = 0; rescue FrozenError => e; puts e.class; end }
p big.dup.frozen?, big.clone.frozen?, big.instance_variables.size
soft = big.clone(freeze: false)
soft["new"] = 3
p soft.instance_variables.size, soft["new"]

# initialize_copy sees the ivars and can write more
class Twin
  attr_reader :a, :log
  def initialize = (@a = [1]; @log = [])
  def initialize_copy(o) = (@a = o.a.dup; @log = [:copied]; @more = 1; @and = 2)
end
t = Twin.new
u = t.dup
u.a << 2
p t.a, u.a, u.log, u.instance_variables, t.instance_variables

# the other holders of ivars: a class, a subclass of a core class, an exception, main
class Host; 45.times { |i| instance_variable_set(:"@h#{i}", i) }; end
p Host.instance_variables.size, Host.dup.instance_variables == Host.instance_variables
p Host.clone.instance_variable_get(:@h44)
class List < Array; def tag(n) = n.times { |i| instance_variable_set(:"@t#{i}", i) }; end
l = List.new([1, 2])
l.tag(20)
m = l.dup
m.instance_variable_set(:@t3, :other)
p m, m.instance_variables.size, l.instance_variable_get(:@t3), m.instance_variable_get(:@t3)
e = RuntimeError.new("x")
12.times { |i| e.instance_variable_set(:"@e#{i}", i) }
p e.instance_variables.size, e.dup.instance_variable_get(:@e11)
30.times { |i| instance_variable_set(:"@main#{i}", i) }
p instance_variables.grep(/main/).size, @main29, Object.new.instance_variables

# a Struct with ivars beside its members
S = Struct.new(*(0...12).map { |i| :"m#{i}" }) do
  def note(n) = n.times { |i| instance_variable_set(:"@n#{i}", i) }
end
s = S.new(*0...12)
s.note(9)
s2 = s.dup
s2.m11 = :x
p s.to_a, s2.m11, s2.instance_variables.size, s == s2, S.new(1).to_a.compact, S.members.size

# an ivar written while inspect or Marshal walks the object
class Nosy
  def initialize(o) = @o = o
  def inspect = (40.times { |i| @o.instance_variable_set(:"@late#{i}", i) }; "nosy")
end
h = Bag.new(%w[first])
h["nosy"] = Nosy.new(h)
puts h.inspect.sub(/0x\h+/, "0x")[/\A#<Bag:0x @first="first", @nosy=nosy/]
p h.instance_variables.size

# many objects with a second block die, others stay
keep = []
300.times do |i|
  b = Bag.new((0...(i % 5 * 11)).map { |j| "v#{j}" })
  keep << b if i % 10 == 4
end
GC.start
p keep.sum { |b| b.instance_variables.size }, keep.all? { |b| b["v43"] == "v43" }

# ivars from several threads, each on objects of the same classes
r = Array.new(4) do |k|
  Thread.new do
    Array.new(40) { |i| Bag.new((0...(i % 9 + k)).map { |j| "v#{j}" }).tap { Thread.pass if i % 10 == 0 } }
      .sum { |b| b.instance_variables.size }
  end
end
p r.map(&:value)

# one site that reads and writes an ivar near the object and far from it,
# with objects that lack it, are frozen, or got theirs in another order
class Site
  attr_accessor :far
  def set(v) = @far = v
  def get = @far
  def add = @far += 1
  def fill(n) = n.times { |i| instance_variable_set(:"@p#{i}", i) }
end
sites = [0, 2, 3, 12, 50].map { |n| Site.new.tap { |o| o.fill(n) } }
2.times { p sites.map(&:get) }
sites.each_with_index { |o, i| o.set(i) if i != 1 }
sites.each { |o| 3.times { o.add } if o.get }
p sites.map(&:get), sites.map(&:far), sites.map { |o| o.instance_variables.last }
sites.each { |o| o.remove_instance_variable(:@far) if o.get }
p sites.map(&:get)
sites.last.set("again")
sites.last.fill(51)
p sites.last.instance_variables.last(3)
sites.last.freeze
begin
  sites.last.set(1)
rescue FrozenError => e
  puts e.class
end
p sites.last.get

# the first instances of classes whose initialize says how many ivars there are, or says it wrong
class First
  def initialize(a, b)
    @a, @b = [b, a].reverse
    @c = @d = @e = a
    @a = b
    return if a == 0
    @f = 6
  end
end
class Second < First
  def initialize(*)
    super
    @g = 7
    @late = 8 if @f
  rescue ArgumentError
    @h = 9
  end
end
class Third < Second; def initialize = @only = 1; end
class Fourth < First; end
[First.new(0, 1), First.new(1, 2), Second.new(1), Second.new(1, 2), Third.new, Fourth.new(1, 2)].each do |o|
  puts o.inspect.sub(/0x\h+/, "0x")
end
class Many
  eval "def initialize; #{(0...45).map { |i| "@m#{i} = #{i}" }.join("; ")}; end"
  def sum = instance_variables.sum { |n| instance_variable_get(n) }
end
p Array.new(3) { Many.new.sum }, Many.new.instance_variables.size
