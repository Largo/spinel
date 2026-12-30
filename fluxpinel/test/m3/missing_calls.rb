# A name with no method, call after call: method_missing, and what takes the call away from it later.

def show(e) = "#{e.class} #{e.message[/\A(private|protected|undefined|super)/]} #{e.respond_to?(:name) ? e.name.inspect : ""}"

class Ghost
  def method_missing(name, *args, **kw, &blk) = [name, args, kw.to_a, blk && blk.call(1)]
  def respond_to_missing?(name, all = false) = name.to_s.start_with?("g")
  def own(x) = [bare, bare(), bare(1), self.bare(2), bare { |v| v + x }]
  def bareword = zork
end

g = Ghost.new
4.times do |i|
  p g.gone, g.gone(1), g.gone(1, a: 2), g.gone(*[1, 2], **{ b: i }), g.gone { |v| v + i }, g.gone = 5
  p g.own(i), g.bareword, g[1, 2], (g[1] = 2), g + 1, -g, g.to_ary, g&.gone
  p g.respond_to?(:gone), g.respond_to?(:other), g.nil?, g.is_a?(Ghost), g.frozen?
end

# the names of Kernel stay private functions
2.times do
  begin
    p g.puts(1)
  rescue NoMethodError => e
    puts show(e)
  end
end

# a method that comes after the call is warm, and goes again
class Late
  def method_missing(n, *a) = [:missing, n, a]
end
l = Late.new
probe = -> { [l.come(1), l.come(2)] }
call = ->(o) { o.come(1) }
3.times { probe.() }
p probe.()
class Late
  def come(x) = [:here, x]
end
p probe.()
class Late
  remove_method :come
end
p probe.()
class Object
  def come(x) = [:object, x]
end
p probe.()
class Object
  remove_method :come
end
module Comes
  def come(x) = [:module, x, super]
end
p probe.()
Late.include(Comes)
p probe.()
class Late
  undef_method :come
end
p probe.()

# a singleton method and an extended module, of one object among others
a, b = Late.new, Late.new
class Late
  def go(x) = [:go, x]
  remove_method :go
end
ask = ->(o) { o.go(1) }
3.times { ask.(a) }
def a.go(x) = [:single, x]
p ask.(a), ask.(b)
b.extend(Module.new { def go(x) = [:extended, x] })
p ask.(a), ask.(b), ask.(Late.new)

# a builtin module that comes to the class
class Coll
  def each = (yield 3; yield 1)
  def <=>(o) = 0
  def method_missing(n, *a) = [:missing, n]
end
c = Coll.new
sorts = -> { [c.sort, c.between?(c, c), c.first] }
3.times { sorts.() }
p sorts.()
Coll.include(Enumerable)
p sorts.()
Coll.include(Comparable)
p sorts.()
class Coll
  def sin2(x) = sin(x)
end
3.times { c.sin2(0) }
p c.sin2(0)
Coll.include(Math)
p c.sin2(0.0)

# the hook itself comes, changes and goes
class Hookless; end
h = Hookless.new
try = lambda do
  h.nope(1)
rescue NoMethodError => e
  show(e)
end
3.times { try.() }
p try.()
class Hookless
  def method_missing(n, *a) = n == :nope ? [:hook, a] : super
end
p try.(), try.()
class Hookless
  def method_missing(n, *a) = [:other, n]
end
p try.()
class Hookless
  remove_method :method_missing
end
p try.()

# a hook that calls super, its error, and the backtrace of one that raises
class Sup
  def method_missing(n, *a) = n == :yes ? 1 : super
  def vcall = nothing
  def fcall = nothing(1)
end
s = Sup.new
3.times do
  p s.yes
  [-> { s.no }, -> { s.vcall }, -> { s.fcall }, -> { s.send(:no, 1) }].each do |f|
    f.()
  rescue NameError => e
    p e.class, e.name, (e.args if e.is_a?(NoMethodError))
  end
end
class Raises
  def method_missing(n, *a)
    raise ArgumentError, "from #{n}"
  end
end
r = Raises.new
3.times do |i|
  r.thing
rescue ArgumentError => e
  puts e.message, e.backtrace.first(2).map { |x| x[/:(\d+):/, 1] }.inspect if i == 2
end

# under BasicObject
class Proxy < BasicObject
  def initialize(t) = @t = t
  def method_missing(n, *a, &b) = @t.__send__(n, *a, &b)
  def shout = upcase + "!"
end
x = Proxy.new("abc")
3.times { p x.upcase, x.shout, x.class, x.to_s, x.is_a?(String), x.sub("a") { "z" }, x == x, !x }

# keywords that a hook flags go on as keywords
class Flag
  ruby2_keywords def method_missing(n, *a) = target(*a)
  def target(*a, k: 0) = [a, k]
end
3.times { p Flag.new.any(1, k: 2), Flag.new.any(1) }

# private and protected methods go to the hook
class Vis
  def method_missing(n, *a) = [:missing, n]
  private def pri = 1
  protected def pro = 2
  def both(o) = [pri, self.pri, o.pro]
end
v = Vis.new
3.times { p v.pri, v.pro, v.both(v) }

# main, a class and a value
class Klass
  def self.method_missing(n, *a) = [name, n, a]
end
3.times { p Klass.find_it(1) }
class Integer
  def method_missing(n, *a) = n == :zork ? [self, n] : super
end
3.times { |i| p i.zork }

# the functions of Kernel on self, and what takes them away
class Kern
  def conv(x) = [Array(x), Integer("12"), Float(1), String(5), format("%02d", 3), __method__]
  def ctl = catch(:t) { throw :t, 4 }
  def rnd = rand(1)
  def sel = [select(1)]
  def bad = Integer("zz")
end
k = Kern.new
3.times { p k.conv(1), k.ctl, k.rnd }
3.times do
  k.bad
rescue ArgumentError => e
  puts e.message, e.backtrace.map { |y| y[/calls\.rb:(\d+):/, 1] }.compact.uniq.first(2).inspect
end
class Kern
  def Array(x) = [:mine, x]
end
p k.conv(1).first
class Kern
  remove_method :Array
end
p k.conv(1).first
module Kernel
  alias old_format format
  def format(*a) = "kernel " + old_format(*a)
end
p k.conv(1)[4]
module Kernel
  alias format old_format
end
p k.conv(1)[4]
def k.catch(t) = [:single, t]
p k.ctl, Kern.new.ctl
class Kern
  undef_method :rand
end
begin
  k.rnd
rescue NoMethodError => e
  puts show(e)
end
KS = Struct.new(:a) do
  def big = select { |v| v > 1 }
  def arr = Array(a)
end
3.times { p KS.new(2).big, KS.new([1]).arr }

# refinements of a missing name and of a function of Kernel
module Refined
  refine(Ghost) { def gone(*) = :refined }
  refine(Kern) { def Integer(*) = :refined }
end
module UsesIt
  using Refined
  def self.go(g) = g.gone(1)
end
3.times { p UsesIt.go(g), g.gone(1) }
