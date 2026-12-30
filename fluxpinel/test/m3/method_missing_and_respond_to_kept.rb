# A call that only method_missing answers, and respond_to? with a respond_to_missing?, from code that runs often:
# whatever changes the answer after that.
class P
  def method_missing(n, *a, k: nil, &b)
    return super if n.to_s.start_with?("no_")
    [n, a, k, b&.call]
  end
  def respond_to_missing?(n, all = false)
    ($asked ||= []) << [n, all]
    n == :zork || n == :hook_only
  end
  def bare = zork
  def bare1(x) = zork(x) { :blk }
  def priv_bare = hidden(1)
  private def hidden(*) = :hidden
end
class Q < P; end
def call(o) = o.zork
def call2(o, x) = o.zork(x, 2)
def callk(o, x) = o.zork(x, k: 3) { :b }
def many(o) = o.zork(1, 2, 3, 4, 5, 6, 7, 8, 9)
def resp(o, n) = o.respond_to?(n)
def respa(o, n) = o.respond_to?(n, true)
def why(o, meth)
  o.public_send(meth)
rescue NoMethodError => e
  [e.class, e.name, e.message[/\A[a-z ]+/], e.receiver.class, e.backtrace.size - caller.size]
end
def bare_why(o)
  o.instance_eval { no_local }
rescue NameError => e
  [e.class, e.name, e.message[/\A[a-z ]+/]]
end
def all(o)
  [call(o), call2(o, 1), callk(o, 1), many(o), o.bare, o.bare1(5), o.priv_bare, o.send(:zork, 1), o.public_send(:zork),
   [o].map(&:zork), (o.zork = 5), o.zork?, o << 1]
end
o = P.new
q = Q.new
3.times { p all(o), all(q) }
p why(o, :no_way), bare_why(o), why(o, :no_way), bare_why(o)
begin
  o.no_direct(1)
rescue NoMethodError => e
  p e.name, e.args[0], e.backtrace.first[/\d+/].to_i - __LINE__
end
$asked = []
3.times { p resp(o, :zork), resp(o, :nope), resp(o, :hidden), respa(o, :hidden), respa(o, :nope), resp(o, :bare), resp(o, "zork") }
p $asked.tally.size, $asked.uniq
def o.zork(*a) = [:single, a]
p call(o), call(q), call2(o, 1), resp(o, :zork)
o = P.new
p call(o), resp(o, :zork)
class Q; def zork(*a) = [:q, a, super]; end
p call(q), call2(q, 9), call(o)
module M; def zork(*a) = [:m, a, (super if a.size > 1)]; end
P.include(M)
p call(q), call2(o, 9), call(o), resp(o, :zork)
class P; undef zork; end
p call(o), resp(o, :zork), call(q)
class P; def later = 1; private def zork = :private; end
p call(o), o.bare, resp(o, :zork), respa(o, :zork)
class P
  def respond_to_missing?(n, all) = n == :once ? P.send(:remove_method, :respond_to_missing?) && true : false
end
p resp(o, :nope), resp(o, :once), resp(o, :once), resp(o, :zork)
class P; remove_method :method_missing; end
p why(o, :zurk), (call(o) rescue $!.name)

# the operators and the names of Object that a class undefined
class D
  %i[to_s == inspect hash].each { undef_method _1 }
  def method_missing(n, *a) = [:d, n, a.size]
end
d = D.new
4.times { p d.to_s, d == 1, d.hash, d + 1, -d, d[1, 2] }
# under BasicObject
class B < BasicObject
  def method_missing(n, *a, &b) = [:basic, n, *a, b && b.call]
  def own = [zork, puts(1), self.puts(2)]
end
b = B.new
4.times { p b.zork, b.puts(1), b.class, b.respond_to?(:x), b.own, b.tap { 3 } }
class B; include ::Kernel; end
p b.class, b.zork, b.respond_to?(:zork)
# a class with method_missing for its instances and itself
class C
  def self.method_missing(n, *a) = [:c, n, *a]
  def self.respond_to_missing?(n, all) = n == :cc
end
4.times { p C.cc(1), C.respond_to?(:cc), C.respond_to?(:dd), C.respond_to?(:new), C.respond_to?(:cc, true) }
def C.cc(*) = :now
p C.cc(1)
# a delegator that adds the methods as they are asked
class Gen
  def method_missing(n, *a)
    self.class.define_method(n) { |*b| [:defined, n, *b] }
    [:first, public_send(n, *a)]
  end
  def respond_to_missing?(*) = true
end
g = Gen.new
3.times { |i| p g.fresh(i), g.respond_to?(:fresh) }
# Enumerable, Comparable and Struct
class E
  include Enumerable
  include Comparable
  def each = yield(1)
  def <=>(o) = 0
  def method_missing(n, *a) = [:e, n]
end
S = Struct.new(:a) { def method_missing(n, *a) = [:s, n] }
3.times { p E.new.map { _1 }, E.new.first, E.new.clamp(E.new, E.new).class, E.new.nope, E.new == 3, S.new(1).to_a, S.new(1).nope, S.new(2).a }
h = Class.new(Hash) { def method_missing(n, *a) = [:h, n, *a] }.new
3.times { p h.zork, h.fetch(1, 2), h.size, h.respond_to?(:zork) }
