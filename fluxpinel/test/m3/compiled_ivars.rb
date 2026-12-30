# Compiled code: instance variables of classes, of objects with many of them, and defined?(@x).

class K
  class << self
    attr_reader :name_, :conf
    def set(v) = @conf = v
    def get = @conf
    def has = defined?(@conf) ? 1 : 0
    def has2 = defined?(@conf)
    def memo = (@memo ||= [1])
    def isdef = (return 5 if defined?(@later); 6)
  end
  @name_ = "k"
end
class K2 < K; @conf = :two; end
def all(k) = [k.name_, k.conf, k.get, k.has, k.has2, k.memo, k.isdef]
80.times { all(K); all(K2) }
p all(K), all(K2)
K.set(3); p all(K), all(K2)
K.instance_variable_set(:@later, 1); p all(K), all(K2)
K.remove_instance_variable(:@conf); p all(K), all(K2)
K.set(nil); p all(K)
80.times { all(K) }; p all(K)
module Mo; class << self; attr_accessor :x; def y = @x; end; end
80.times { Mo.x; Mo.y }; p Mo.x, Mo.y; Mo.x = 1.5; p Mo.x, Mo.y; Mo.x = "s"; p Mo.x, Mo.y
class Object; def oiv = @oiv; end
80.times { K.oiv; Mo.oiv; 1.oiv; "a".oiv; :a.oiv; nil.oiv; [].oiv; Object.oiv; Comparable.oiv }
K.instance_variable_set(:@oiv, 4); p K.oiv, Mo.oiv, Object.oiv, 1.oiv
s = "str".dup; s.instance_variable_set(:@oiv, 9); p s.oiv, "str".oiv
# many ivars, set in several orders
class Big
  attr_reader :a, :b, :c, :d, :e, :f, :g, :h
  attr_accessor :z
  def initialize(m) = m.each { |k| instance_variable_set("@#{k}", k) }
  def rd = [@a, @b, @c, @d, @e, @f, @g, @h, @z]
  def df = [defined?(@a), defined?(@h), defined?(@z)].map { |x| x ? 1 : 0 }
  def dh = defined?(@h) && @h
  def wh(v) = @h = v
  def drop(k) = remove_instance_variable(k)
end
Big.new([:a])
xs = [Big.new([:a]), Big.new(%i[a b c d e f g h]), Big.new(%i[h g f e]), Big.new([]), Big.new(%i[z a h])]
def rall(x) = [x.rd, x.df, x.dh, x.a, x.b, x.h, x.z]
80.times { xs.each { |x| rall(x) } }
xs.each { |x| p rall(x) }
80.times { rall(xs[1]) }
xs[1].wh(1); p rall(xs[1]); xs[1].wh(2.5); p rall(xs[1]); xs[1].drop(:@h); p rall(xs[1]); xs[1].wh(nil); p rall(xs[1])
xs[3].wh(7); p rall(xs[3]); xs[1].z = 5; p rall(xs[1])
p xs[1].instance_variables, xs[2].instance_variables, xs[3].instance_variables
ys = Array.new(50) { |i| Big.new(%i[a b c d e f g h z].rotate(i % 9)) }
3.times { ys.each { |y| rall(y) } }
p ys.map { |y| rall(y) }.uniq.size, ys.map(&:instance_variables).uniq.size
class Sub < Big; def dd = defined?(@h); def q = @q; end
t = Sub.new(%i[a b]); 80.times { t.dd; t.q; t.h }
p t.dd, t.q, t.h; t.wh(1); p t.dd, t.h; t.instance_variable_set(:@q, 1); p t.q
p t.dd.frozen?, t.dd.equal?(t.dd)
p((defined?(@nope)), (defined?(@nope) || 3)); @nope = 1; p defined?(@nope)
def meta(o) = o.instance_eval { [@a, defined?(@a)] }
80.times { meta(t); meta(K); meta(1) }; p meta(t), meta(K), meta(1)
class Set0 < Set; def iv = @hash; def dv = defined?(@foo); end
80.times { Set0.new([1]).dv }; p Set0.new.dv, Set0.new([1]).iv.class
