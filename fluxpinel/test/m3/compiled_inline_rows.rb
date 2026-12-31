# Small builtin methods that compiled code answers with no call, for receivers and arguments of changing kinds.
def text(s, i) = [s.empty?, s.bytesize, s.getbyte(i), s.getbyte(-1), s.getbyte(3)]
def sizes(h) = [h.size, h.length, h.empty?, h.count]
def ends(a) = [a.first, a.last, a.any?, a.none?]
def same(a, b) = a.equal?(b)
def ice(v) = v.freeze
def order(a, b) = a <=> b

def all(*lists)
  out = []
  40.times { out = yield(*lists) }
  out
end

words = ["", "a", "abcd", "\xFF\x01".b, "grün", :sym.name]
p(all(words) { |w| w.map { |s| text(s, 1) } })
p(all(words) { |w| w.map { |s| text(s, -2) } })
p(all([{}, { a: 1 }, { "b" => 2, 3 => nil }]) { |l| l.map { |h| sizes(h) } })
p(all([[1], [nil, 2], ["x", :y, 3.5], [false, nil], [[1], {}]]) { |l| l.map { |a| ends(a) } })
p ends([])
p all([[], [1.5, 2]]) { |l| l.map { |a| ends(a) } }

str = +"one"
values = [nil, true, false, 1, -1, 2**70, 1.5, 0.0, -0.0, :a, str, "one", [1], {}, Object, String, 1..2]
p(all(values) { |v| v.map { |a| v.map { |b| same(a, b) ? 1 : 0 }.join } })
def with_nil(a) = [a.equal?(nil), a.equal?(true), a.equal?(5), a.equal?(:a), nil.equal?(a), 5.equal?(a), :a.equal?(a), true.equal?(a)]
p(all(values) { |v| v.map { |a| with_nil(a).map { |x| x ? 1 : 0 }.join } })

frozen = ["lit".freeze, :sym, 5, nil, 2.5, [1, 2].freeze, { a: 1 }.freeze, (1..3)]
p(all(frozen) { |f| f.map { |v| ice(v).equal?(v) } })
fresh = []
60.times { |i| fresh << (i.even? ? "s#{i}" : [i]) }
fresh.each { |v| ice(v) }
p fresh.all?(&:frozen?)
begin
  fresh[1] << 1
rescue => e
  p e.class, e.message
end
begin
  fresh[0] << "x"
rescue => e
  p e.class, e.message
end

nums = [1, 2, -3, 2**65, 1.5, 2.0, Float::NAN, Float::INFINITY, -Float::INFINITY, nil, "a", "b", :a]
p(all(nums) { |n| n.map { |a| n.map { |b| order(a, b) } } })

# the same calls once the program has a method of the name
def many(s, a, h) = [s.empty?, s.bytesize, a.first, a.last, h.size, h.empty?, a.equal?(a), s <=> "b"]
40.times { many("abc", [1, 2], { a: 1 }) }
p many("abc", [1, 2], { a: 1 })
class String
  def empty? = :mine
  def bytesize = super + 100 rescue :none
end
p many("abc", [1, 2], { a: 1 })
class Array
  def first = :first_of_mine
  def equal?(o) = :eq
end
class Hash
  def size = -1
end
p many("abc", [1, 2], { a: 1 })
special = +"abc"
def special.empty? = :single
p [special, "x"].map { |s| s.empty? }
