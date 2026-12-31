# Instance variables of instances of subclasses of String, Array, Hash and Time in compiled code.
class Tag < String
  attr_accessor :safe
  def initialize(s = "", safe = true)
    super(s)
    @safe = safe
    @n = 0
  end
  def bump = @n += 1
  def n = @n
  def safe? = @safe
  def +(o) = self.class.new(super(o), @safe && (o.is_a?(Tag) ? o.safe? : false))
  def initialize_copy(o)
    super
    @copied = true
  end
  def copied = @copied
  def late = @late ||= bump
end
class Row < Array
  def initialize(*a)
    super(a)
    @sum = nil
  end
  def sum_of = @sum ||= sum
  def reset
    @sum = nil
    self
  end
end
class Opts < Hash
  def note(k)
    (@seen ||= []) << k
    self[k]
  end
  def seen = @seen
end
class Moment < Time
  def tag = @tag
  def tag=(v)
    @tag = v
  end
end

r = nil
40.times do |i|
  t = Tag.new("a")
  3.times { t.bump }
  u = t + Tag.new("b", false)
  w = t + Tag.new("c")
  c = t.dup
  c.bump
  row = Row.new(1, 2, i)
  row.sum_of
  row << 5
  o = Opts.new
  o[:a] = 1
  o.note(:a)
  o.note(:b)
  m = Moment.at(i)
  m.tag = :x if i.odd?
  r = [t, t.n, t.safe?, u, u.safe?, u.class, w.safe?, c, c.n, c.copied, t.copied, t.late, t.late, t.n, row.sum_of, row.reset.sum_of, o.seen, o.size, m.tag, m.to_i, Tag.new.instance_variables, Opts.new.seen]
end
p r

def set(o) = o.instance_variable_set(:@z, 1)
[Tag.new("f").freeze, Row.new(1).freeze, Opts.new.freeze, Moment.at(0).freeze].each do |f|
  begin
    f.is_a?(Tag) ? f.bump : f.is_a?(Row) ? f.reset : f.is_a?(Opts) ? f.note(1) : f.tag = 1
  rescue => e
    p e.class, e.message[0, 40]
  end
end
begin
  40.times { Tag.new("x").freeze.bump }
rescue => e
  p e.class
end

# many instance variables, set in another order
class Wide < Hash
  def fill(l) = l.each { |i| instance_variable_set(:"@v#{i}", i) }
  def read = [@v1, @v2, @v9, @v20, @none]
end
40.times { |i| x = Wide.new; x.fill(i.even? ? (1..20) : [9, 1]); r = [r[-1], x.read] }
p r
x = Wide.new
x.fill(1..3)
x.remove_instance_variable(:@v2)
p x.read, x.instance_variables

# they live as long as the object
keep = Array.new(200) { |i| t = Tag.new("k#{i}", [i]); t.bump; t }
GC.start
p keep.sum { |t| t.safe?[0] + t.n }, keep.each_with_index.all? { |t, i| t == "k#{i}" }

# << of a text, a subclass and an Integer on one site
def add(s, x) = s << x
out = []
40.times { out = [Tag.new("s"), "a", 65, 200, 0x20AC].map { |v| add(+"_", v) } }
p out, (add(+"", nil) rescue [$!.class, $!.message]), (add(+"", -1) rescue [$!.class, $!.message])
40.times { out = add(add("\x01".b, 65), 200) }
p out, out.encoding
p((add("f".freeze, 65) rescue $!.class), (add("f".freeze, "a") rescue $!.class))
def cases(s) = [s.upcase, s.downcase]
40.times { out = ["aBc", "Grün", :xY.name, "", Tag.new("Tt")].map { |s| cases(s) } }
p out, out.last.map(&:class)
def affix(s, x) = [s.start_with?(x), s.end_with?(x)]
40.times { out = [affix(:"abc?", "?"), affix(:abc, "ab"), affix(:ab, "abc"), affix("abc", "c"), affix(:"grün", "n"), affix(:"grün", "grü")] }
p out
def zones(t) = [t.utc?, t.gmt?]
40.times { out = [zones(Time.at(0)), zones(Time.at(0).utc), zones(Time.new(2020, 1, 1, 0, 0, 0, "+00:00")), zones(Moment.at(0).utc)] }
p out
big = (2**64)..(2**66)
half = 5..2**70
def inside(g, x) = [g.cover?(x), g.include?(x), g === x]
40.times { out = [inside(big, 1), inside(half, 4), inside(half, 5), inside(half, 2**69), inside(5...2**70, 2**70), inside(-2**70..3, 3), inside(half, 5.5)] }
p out
