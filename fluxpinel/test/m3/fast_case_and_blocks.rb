# case/when, ==, blocks and the builtin calls that the interpreter answers
# without the chain of name tests, each at a call site that runs again after
# the program changed what the name means.
def err; yield; rescue Exception => e; "#{e.class}: #{e.message}"; end
def cs(o)
  case o
  when Integer then :int
  when Comparable then :cmp
  when Array, Hash then :coll
  when Struct then :struct
  when StandardError then :err
  when Class then :class
  when Enumerable then :enum
  when Kernel then :kern
  else :else
  end
end
S = Struct.new(:a)
class Pt; include Comparable; attr_reader :v; def initialize(v) = @v = v; def <=>(o) = v <=> o.v; end
class Pl; end
class Sub < Array; end
class My < StandardError; end
class Bas < BasicObject; end
3.times { p [1, 2**70, "s", :a, 1.5, [], {}, Sub.new, S.new(1), My.new, S, Kernel, Pt.new(1), Pl.new, 1..2, nil, true].map { |x| cs(x) } }
# === redefined
def isp(k, x) = k === x
3.times { p isp(Pl, Pl.new), isp(Pl, 1) }
class Pl; def self.===(o) = :mine; end
p isp(Pl, 1)
class Pt; class << self; undef_method :===; end; end
p err { isp(Pt, 1) }
o = Object.new
def o.x = 1
module Ex; end
p isp(Ex, o); o.extend(Ex); p isp(Ex, o)
def eqs(a, b) = [a == b, a != b, a.equal?(b), a === b]
a = Pt.new(1); b = Pt.new(1); c = Pl.new
2.times { p eqs(a, b), eqs(a, a), eqs(c, c), eqs(c, nil), eqs(c, 1), eqs(c, a) }
class Pl; def ==(o) = o == 5; end
p eqs(c, 5), eqs(c, c)
class Kid < Pl; end
p eqs(Kid.new, 5)
class Z; end
def (z = Z.new).==(o) = :sing
p eqs(z, 1), eqs(Z.new, 1)
# blocks
ar = [[1, 2], [3, 4], 5]
ar.each { |x| p x }; ar.each { |x, y| p [x, y] }; ar.each { |x, | p x }; ar.each { |x, y = 9| p [x, y] }
ar.each_with_index { |x, i| p [x, i] }; ar.each_with_index { |x| p x }; ar.each_with_index { |(q, w), i| p [q, w, i] }
p ar.map { |x| x }, ar.map { _1 }, ar.map { it }, ar.map { |*x| x }, ar.map { |x; y| y }
p [1, 2, 3, 4].select { |x| x.even? }, [1, 2, 3].reject { |x| x > 1 }, [1, 2, 3].each { |x| break x * 10 if x == 2 }
p [1, 2, 3].map { |x| next 0 if x == 2; x }
def ret = [1, 2].each { |x| return x }
p ret, 3.times { }, 5.times { |i| break i if i == 3 }
g = [1, 2]; g.each { |x| g << x + 2 if g.size < 6 }; p g
procs = []; 3.times { |i| procs << -> { i += 1 } }; p procs.map(&:call), procs.map(&:call)
s = +"héllo"
p s.bytesize, s.getbyte(1), s.getbyte(-1), s.getbyte(99), s.setbyte(0, 65), s, s.setbyte(-1, 66), s, s.setbyte(0, 300), s.valid_encoding?
t = s.dup; t.setbyte(0, 67); p s, t
p "12ab".to_i, "x".to_i, ("9" * 30).to_i, (+"q").equal?(1), s.include?("llB"), s.start_with?("é"), s.end_with?("B")
p s.start_with?("a", "b"), s.start_with?(/./)
f = "lit".freeze; p((+f).equal?(f), (+s).equal?(s))
h = {1 => 2, "a" => 3, nil => 4}; h.default = 7
p h.delete(1), h.delete(1), h.delete("a"), h.has_key?(nil), h.include?(1), h.member?(nil), h.delete(8) { |k| k }, h
p 1 <=> 2, 2 <=> 2, 1.5 <=> 1.0, (0.0/0) <=> 1.0, (1.0/0) <=> 1.0, 2.0**0.5, (-8.0)**(1.0/3), (2**62 - 1 + 2**62).succ, (-2**63).pred, +3, +1.5
class Array; def each_with_index = :mine; end
p [1].each_with_index { }, [1].map { |x| x + 1 }
class Integer; def times = :nope; end
p 3.times { p 1 }
