# The ruby2_keywords flag is that of the def or of the block, so each method
# that the same def or block makes has it, as an alias does
def flag(l) = Hash.ruby2_keywords_hash?(l.last)

ks = 3.times.map do |i|
  Class.new do
    def rest(*a) = a
    def other(*a) = a
    define_method(:block) { |*a| a }
    define_method(:plain) { |*a| a }
    alias_method :again, :rest
    ruby2_keywords(:rest, :block) if i == 1
  end
end
ks.each do |k|
  o = k.new
  p [flag(o.rest(a: 1)), flag(o.again(a: 1)), flag(o.other(a: 1)), flag(o.block(a: 1)), flag(o.plain(a: 1))]
end

b = proc { |*a| a }
p flag(b.call(a: 1))
k = Class.new { define_method(:made, &b); ruby2_keywords(:made) }
p flag(b.call(a: 1)), flag(k.new.made(a: 1)), flag(k.new.made({ a: 1 }))

def target(*a, k: 0) = [a, k]
m = Module.new do
  def self.pass(*a) = target(*a)
  def self.target(*a, k: 0) = [a, k]
  singleton_class.send(:ruby2_keywords, :pass)
end
p m.pass(1, k: 2), m.pass(1, 2)

# Methods of one definition are ==, and one key of a Hash
class Shared
  def one(a) = a
  alias two one
  attr_reader :r
  define_method(:three) { 3 }
  alias four three
  alias r2 r
end
s = Shared.new
h = {}
%i[one two three four r r2 one].each { |n| (h[s.method(n)] ||= []) << n }
p h.values, h.size, s.method(:one).hash == s.method(:two).hash, s.method(:one) == s.method(:three)
hs = {}
objs = 200.times.map { |i| o = Object.new; o.define_singleton_method(:x) { i }; def o.y(a = 1) = a; o }
objs.each { |o| hs[o.method(:x)] = 1; hs[o.method(:y)] = 2; hs[o.method(:x)] = 3 }
p hs.size, hs[objs[7].method(:x)], hs[objs[7].method(:y)], hs[Object.new.method(:to_s)]
objs = hs = nil
GC.start
objs = 300.times.map { |i| o = Object.new; o.define_singleton_method(:x) { i }; o.singleton_class.alias_method(:z, :x); o }
p objs.each_with_index.all? { |o, i| o.x == i && o.z == i && o.method(:x) == o.method(:z) }
p objs.map { |o| o.method(:x).unbind }.uniq.size
