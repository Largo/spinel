# o.x = v from code that runs often: the value of the expression, the writers of attr_writer, Struct, def and
# method_missing, and those that refuse.
class A
  attr_accessor :x, :y
  attr_reader :log
  def initialize = @log = []
  def odd=(v)
    @log << v
    :other
  end
  def []=(*a) ; @log << a; :other; end
  def own(v) = (self.priv = v)
  def twice(v) = (self.x = self.y = v)
  def tail(v) = self.x = v
  def value(v) = [(self.x = v), x]
  private def priv=(v)
    @x = [:priv, v]
  end
  protected attr_writer :prot
  def prot_of(o, v) = o.prot = v
end
class M
  def method_missing(n, *a) = $seen = [n, a]
  def respond_to_missing?(*) = true
end
S2 = Struct.new(:a, :b)
def set(o, v) = o.x = v
def cond(o, v) = (o.x = v) ? 1 : 2
def try(o, v)
  o.x = v
rescue NoMethodError, FrozenError => e
  [e.class, e.backtrace.first[/:(\d+):/, 1].to_i - __LINE__]
end

a = A.new
r = nil
i = 0
while i < 40
  r = (a.x = i)
  a.y = a.x + 1
  a.odd = i if i > 37
  a[i, 1] = 2 if i > 38
  z = (a.odd = [i]) if i == 39
  q = (a[1, 2, 3] = 4) if i == 39
  i += 1
end
p r, a.x, a.y, a.log, z, q
p a.own(3), a.x, a.twice(4), a.y, a.tail(5), a.value(6)
b = A.new
p a.prot_of(b, 7), b.instance_variable_get(:@prot)
40.times { |k| set(a, k); cond(a, k) }
p set(a, 1), cond(a, nil), cond(a, 1), a.x

i = 0
out = while i < 5
  i += 1
  a.x = (break [:broke, i] if i == 3; i)
end
p out, a.x
i = 0
while i < 5
  i += 1
  a.y = (next if i > 3; i)
end
p a.y

m = M.new
p set(m, 9), $seen
s = S2.new(1, 2)
i = 0
while i < 30
  s.a = s.b + i
  s.b = (s.a = i)
  i += 1
end
p s.a, s.b
40.times { try(a, 1) }
p try(a.dup.freeze, 1), try(Object.new, 1), try(a, 2)
def a.x=(v)
  @x = [:single, v]
end
p try(a, 3), a.x, try(b, 3), b.x
class A
  def x=(v)
    @x = [:again, v]
  end
end
p try(b, 4), b.x
class A; private :x=; end
p try(b, 5), b.x
class A; undef x=; end
p try(b, 6), b.x
begin
  a.public_send(:odd=)
rescue ArgumentError => e
  p e.message
end
