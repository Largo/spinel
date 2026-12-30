# A Set that holds no member shares one Array with all others: each operation on
# such a Set, and one that fills, empties and fills again, touches no other Set
require "set"

def els(s) = s.to_a.inspect
def err = yield && nil rescue puts("#{$!.class}")

others = Array.new(3) { Set.new }

# reads, and the methods that take out what is not there
[Set.new, Set.new.compare_by_identity, Set.new([1]).delete(1), Set.new([1]).clear, Set.new([]).dup].each do |s|
  p s.size, s.empty?, s.include?(1), s.to_a, s.first, s.min, s.sum, s.sort, s.any?, s.none?
  p s.delete(1).size, s.delete?(1), s.subtract([1, 2]).size, s.subtract((1..40).to_a).size, s.clear.size
  p s.select! { true }, s.reject! { true }, s.keep_if { false }.size, s.delete_if { true }.size, s.map! { 1 }.size
  p s.each { p 1 }.equal?(s), s.each.to_a, s.reset.size, s.flatten.size, s.flatten!, s.classify { 1 }
  p s.divide { 1 }.size, s.divide { |a, b| a == b }.size
  p s == Set.new, s.eql?(Set.new), s.hash == Set.new.hash, s.subset?(Set[1]), s.superset?(Set[1]), s.disjoint?(Set[1])
  p els(s | [1]), els(s & [1]), els(s - [1]), els(s ^ [1]), els(s + [2]), s.group_by { 1 }, s.partition { 1 }
  p els(s.dup << 4), els(s.clone << 5), s.size
  s << 1 << 2 << 1
  p els(s)
  s.delete(1)
  p els(s), s.add?(2), s.add?(3).equal?(s), els(s)
  p els(s.dup.clear << 7), els(s)
end

# to_a and the Array of a walk are the caller's own
a = Set.new.to_a
a << 1
p a, Set.new.to_a, Set.new.each.to_a << 2, Set.new.to_a

# replace, merge and Set[] from and into empty ones
s = Set[1, 2, 3]
p els(s.replace([])), els(s << 9), els(s.replace(Set.new)), els(s << 8), els(s.merge([], Set.new))
p els(s.replace([4, 5])), els(Set.new.replace(Set[6])), els(Set.new.merge(Set[6], [7]))
p els(Set[]), els(Set.new(nil)), els(Set.new([1]) { |x| x + 1 })

# past eight members and back, by each way out
fill = ->(t) { 12.times { |i| t << "k#{i}" }; t }
t = fill[Set.new]
12.times { |i| t.delete("k#{i}") }
p t.size, els(t << :x), t.include?(:x), t.include?("k1")
t = fill[Set.new]
t.reject! { true }
p t.size, els(t << :y), t.include?(:y)
t = fill[Set.new]
t.select! { |x| x == "k3" }
p els(t), t.include?("k3"), els(t.reset), t.include?("k3"), els(t << "k4"), t.delete?("k3").equal?(t), els(t)
t = fill[Set.new].clear
p els(fill[t]) == els(fill[Set.new]), t.include?("k11"), t.size
big = Set.new((1..300).to_a)
p big.delete_if { |x| big.clear if x == 5; true }.size, els(big << 1)
big = Set.new((1..300).to_a)
p big.keep_if { |x| x == 299 }.size, els(big << 1), big.include?(299)

# an identity Set, and one that becomes one
x = "a"
i = Set.new.compare_by_identity
i << x << x.dup
p i.size, i.include?(x), i.delete(x).size, i.include?(x), els(i.dup), i.dup.compare_by_identity?
p els(i.clear << x), i.compare_by_identity?, els(i.map! { |v| v + "b" }), i.include?("ab"), i.compare_by_identity?
n = Set[1, 2]
n.compare_by_identity
p els(n), n.include?(1), els(n.delete(1)), els(n << 3)
p Set.new.compare_by_identity.replace([1]).compare_by_identity?, Set.new.replace(i).compare_by_identity?

# a hash or an eql? that changes the Set in the middle of a lookup (only what
# CRuby 3.3, whose Set is a Hash, takes too)
class Meddler
  attr_accessor :at_hash, :at_eql
  def hash = (at_hash&.call; 7)
  def eql?(_o) = (at_eql&.call; true)
end
%i[include? add].each do |op|
  [[1], [4, 5, 6]].each do |from|
    m = Meddler.new
    s = Set.new(from)
    m.at_hash = -> { m.at_hash = nil; 9.times { |k| s << k } }
    s.send(op, m)
    p [op, s.size, s.to_a.first(9)]
  end
end
m = Meddler.new
s = Set.new
m.at_hash = -> { m.at_hash = nil; 9.times { |k| s << k } }
s << m
p s.size, s.include?(8), s.include?(m)
{ include?: 3, add: 1, delete: 1 }.each do |op, n|
  [-> (q) { 3.times { |k| q << k } }, -> (q) { q.clear }, -> (q) { q.replace([1]) }].first(n).each do |change|
    a = Meddler.new
    b = Meddler.new
    q = Set[a]
    b.at_eql = -> { b.at_eql = nil; change[q] }
    q.send(op, b)
    r1 = q.to_a.map { |v| v.is_a?(Meddler) ? :m : v }
    q = Set[a]
    b.at_hash = -> { b.at_hash = nil; change[q] }
    q.send(op, b)
    p [op, r1, q.to_a.map { |v| v.is_a?(Meddler) ? :m : v }]
  end
end

# frozen ones
f = Set.new.freeze
err { f << 1 }
err { f.delete(1) }
err { f.clear }
p f.size, f.frozen?, f.dup.frozen?, els(f.dup << 1), f.clone.frozen?, els(f | [2]), els(f)

# loaded ones, and a subclass with a constant of the same name
p els(Marshal.load(Marshal.dump(Set.new))), els(Marshal.load(Marshal.dump(Set.new)) << 2)
i = Marshal.load(Marshal.dump(Set.new.compare_by_identity))
p i.compare_by_identity?, els(i << x), i.include?(x), i.include?(x.dup)
class Named < Set
  NO_MEMBERS = 5
  def nothing = NO_MEMBERS
end
p els(Named.new << 1), Named.new.nothing, els(Named.new.dup << 3)
p Set.new.inspect == Set.new([]).inspect

p others.map(&:size), others.map { |o| els(o << 1) }
