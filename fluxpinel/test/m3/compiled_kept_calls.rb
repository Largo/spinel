# Compiled code: builtin methods whose lookup a call keeps, for receivers and arguments of many kinds, and blocks |(a, b)|.

def ks(r, a)
  [r.to_s, r.empty?, r.include?(a), r + a, r == a, r.start_with?(a), r.index(a), r << a, r.freeze.frozen?]
end
def key(h, k); [h.key?(k), h[k], h.fetch(k, 5), h.dig(k), h.size, h.empty?, h.delete(k)]; end
def poly(x); [x.to_s, x.nil?, x.hash == x.hash, x.dup == x, x.frozen?, x.inspect]; end
def arr(a, x); [a.first, a.last, a.include?(x), a.index(x), a.join("-"), a.dup, a.empty?, a.size, a.push(x).size, a.pop, a.freeze.equal?(a)]; end
def pairs(a)
  o = []
  a.each { |(x, y)| o << [y, x] }
  o << a.map { |(x, y)| "#{x}#{y}" } << a.select { |(x, y)| y } << a.find { |(x, y)| y == 2 }
  a.each_with_index { |(x, y)| o << [x, y] }
  a.each_with_index { |(x, y), i| o << [x, y, i] }
  o << yy([1, 2]) { |(x, y)| [x, y] } << yy(3) { |(x, y)| [x, y] } << yy2(1, 2) { |(x, y)| [x, y] } << yy2([5, 6, 7], 2) { |(x, y)| [x, y] }
  o << yy([1, 2, 3]) { |(x, y)| [y, x] } << yy([1]) { |(x, y)| [y, x] } << yy([[1, 2], 3]) { |(x, y)| [y, x] }
  o << proc { |(x, y)| [x, y] }.call([8, 9]) << lambda { |(x, y)| [x, y] }.call([8, 9]) << proc { |(x, y)| [x, y] }.call([8, 9], 1) << proc { |(x, y)| [x, y] }.arity
  o
end
def yy(a); yield a; end
def yy2(a, b); yield a, b; end
class Conv; def to_ary = [:c, :d]; def inspect = "conv"; end
class A2 < Array; def to_ary; [:no]; end; end
class S2 < String; def to_s; "S2!"; end; def empty?; :s2; end; end
def rules(s)
  r = [[/zzz/, "x"], [/^q/, "w"], [/(b)c/, '\1-']]
  r.each { |(re, to)| break if s.sub!(re, to) }
  [s, $1, $~]
end
def shl(a, b) = a << b
def cmp(a, b); [a == b, a != b, a.eql?(b), a.equal?(b), a === b]; end
class Pm; define_method(:pp2) { |(a, b)| [a, b] }; end
vals = [1, 2.5, :sy, nil, true, false, "str", [1, [2]], { a: 1 }, (1..3), Time.at(0).utc, /x/i, 1 << 70, :obj, Conv, 1r]
r = nil
70.times do |n|
  r = [ks(+"abc", "b"), (ks(S2.new("abc"), "b") rescue $!.class), key({ 1 => 2, a: 3, "s" => 4, nil => 5, [1] => 6 }, [1, :a, "s", nil, [1], 9.5, Conv][n % 7]),
       poly(vals[n % 16 == 12 ? 0 : n % 16]), arr([1, "2", :x], [1, "2", :x, nil][n % 4]), arr(A2.new([1]), 1), pairs([[1, 2], [3], 4, [5, 6, 7], Conv.new, A2.new([7, 8])]),
       rules(+"abcd"), rules(+"qbc"), rules(+"none"), shl(+"a", "b"), shl([1], 2), shl(3, 2), shl(+"a", 66), (shl("a".freeze, "b") rescue $!.message),
       cmp(vals[n % 16], vals[(n / 3) % 16]), Pm.new.pp2([1, 2]), (Pm.new.pp2(1, 2) rescue $!.message)]
  puts r.inspect if n % 7 == 0 || n > 50
end
$LOAD_PATH << "zz"
def lp(a); [a.last, a.include?("zz"), a.empty?, a.first.class]; end
40.times { r = [lp($LOAD_PATH), lp(["zz"])] }
p r
class String; def to_s; "mine"; end; end
def tos(x); x.to_s; end
p tos("a"), ks(+"abc", "b")
class Hash; def key?(k); :hk; end; end
p key({ 1 => 2 }, 1)
