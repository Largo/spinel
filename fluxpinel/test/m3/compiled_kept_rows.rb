# Compiled code: the kept calls of Regexp, of encodings and of big Integers, new of builtin classes, splats in an Array.

def show(*a) = puts(a.map { |x| x.inspect }.join(" "))
def err; yield; rescue => e; puts "#{e.class}: #{e.message}"; end
S1 = ["abc", "xyz", "", "a\xffb", "äöü", "\xE4".dup.force_encoding("ISO-8859-1"), "a\0b".b]
def mt(s, r) = s.match?(r)
def rm(r, s) = r.match?(s)
def su(s, r, t) = s.sub!(r, t)
def gs(s, r, t) = s.gsub!(r, t)
200.times do |i|
  "zz" =~ /z/
  S1.each do |s|
    begin; x = mt(s, /b/); rescue => e; x = e.class; end
    begin; y = rm(/y/, s); rescue => e; y = e.class; end
    t = s.dup
    begin; z = su(t, /q/, "1"); rescue => e; z = e.class; end
    begin; w = gs(t, /b/, "-"); rescue => e; w = e.class; end
    show x, y, z, w, t.bytes, t.encoding, $~ && $~[0] if i % 199 == 0
  end
  show $~[0] if i % 199 == 0
end
def frz; "abc".freeze.sub!(/q/, "") ; end
50.times { err { frz } if _1 > 48; begin; frz; rescue FrozenError; end }
def nm(r, s) = r.match?(s)
50.times { nm(/a/, "a") }
show nm(/a/, nil), nm(/a/, :abc)
err { nm(/a/, 5) }
err { mt("a", 5) }
show mt("abc", "b")
def fe(s, e) = s.force_encoding(e)
100.times do |i|
  t = "a\xE4".dup
  fe(t, "BINARY"); a = t.encoding
  fe(t, Encoding::UTF_8); b = t.valid_encoding?
  fe(t, "ISO-8859-1")
  show a, b, t.encoding, t.length if i % 99 == 0
end
err { fe("a".freeze, "UTF-8") }
err { fe("a".dup, "nope") }
def bb(s) = s.b
100.times { |i| t = "aä"; u = bb(t); show u.encoding, u, u.equal?(t), u.frozen? if i % 99 == 0 }
def sn(s) = s.name
def se(s) = s.empty?
100.times { |i| show sn(:foo), sn(:foo).frozen?, se(:foo), se(:""), sn(:foo).equal?(sn(:foo)) if i % 99 == 0; sn(:a); se(:a) }
B = 2**70
def big(a, b) = [a == b, a < b, a <= b, a > b, a >= b, a <=> b, a.frozen?, a.dup.equal?(a), a.clone == a, a.nil?]
100.times do |i|
  [[B, B], [B, B + 1], [B, 5], [5, B], [B, 1.5], [-B, 0], [B, 2.0**70], [B, Float::INFINITY], [B, Float::NAN], [B, nil]].each do |a, b|
    r = begin; big(a, b); rescue => e; [e.class, e.message]; end
    show r if i % 99 == 0
  end
end
class Integer; alias old_lt <; def <(o) = o == 7 ? :mine : old_lt(o); end
show B < 7, B < 8, 3 < 7
class Integer; def <(o) = old_lt(o); end
class Regexp; alias om match?; def match?(s) = s == "zap" ? :zap : om(s); end
show rm(/a/, "zap"), rm(/a/, "a")
class Regexp; def match?(s) = om(s); end
def ns = String.new
def nd(x) = String.new(x)
def na(n) = Array.new(n) { |i| i * 2 }
def nb(n) = Array.new(n) { |i| break 9 if i == 2; i }
def nh = Hash.new { |h, k| h[k] = k * 2 }
def nx = Hash.new(4)
def nc(*a, **k) = String.new(*a, **k)
100.times do |i|
  h = nh; h[3]; g = nx
  r = [ns.encoding, nd("ab"), nd("ab").frozen?, na(3), nb(4), h, g[1], nc("a", encoding: "BINARY").encoding, Hash.new(capacity: 5), Array.new(2, 0), Array.new([1])]
  show(*r) if i % 99 == 0
end
err { Array.new(-1) }
err { Hash.new(1) { } }
err { String.new(4) }
class SB < String
  def initialize(s = ""); @x = 1; super; end
  attr_reader :x
end
class HH < Hash
  def initialize(o = nil, &b); @o = o; super(&b); end
  attr_reader :o
end
class AA < Array
  def initialize(n, v = 0); super(n) { |i| i + v }; end
end
class A2 < Array; end
class TT < Time; def initialize(y); super(y, 1, 2); end; end
def mk(i) = [SB.new, SB.new("ab"), HH.new(3) { |h, k| k }, AA.new(3), AA.new(2, 5), A2.new(2, 1), TT.new(2001).day]
100.times { |i| r = mk(i); show(*r, r.map(&:class), r[0].x, r[1].x, r[2][7], r[2].o) if i % 99 == 0 }
err { SB.new(1, 2) }
err { SB.new(3) }
err { AA.new }
class SB; def initialize(s = "zz"); super(s + "!"); end; end
show SB.new, SB.new("a"), SB.new.x
class SB; remove_method :initialize; end
show SB.new("q")
class String; class << self; alias on new; def new(*a) = a.empty? ? "none" : on(*a); end; end
show ns, nd("b")
class << String; remove_method :new; end
show ns, nd("b")
def sp(a, b, *r) = [*a, 1, *b, *nil, *r, b]
def s2(a) = [a.size, *a, a << 9, *a]
def s3(a) = (a = [*a, a.size]; a)
def s4(*) = [*, 1]
class Ta; def to_a = [:t, 1]; end
class Tb; def to_a = 5; end
100.times do |i|
  r = [sp([1], { a: 1 }, 7, 8), sp(1..3, nil), s2([1]), s3([4, 5]), s4(3), sp(Ta.new, "x"), [*"a"], [*1..3]]
  show(*r) if i % 99 == 0
end
err { sp(Tb.new, 1) }
show((1..3).map { |x| [*[x] * x, *(next 0 if x == 2; [x])] })
