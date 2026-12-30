# Walks of a String or a Symbol Range with a block: the few members of a short
# one at once, and those of a long one step by step.
r = ("a".."e")
p r.each { |x| print x }
p r.map { |x| x * 2 }, r.select { |x| x > "b" }, r.each_with_index.to_a, r.find { |x| x == "c" }, r.step(2).to_a
p r.inject { |a, b| a + b }, r.each_slice(2).to_a, r.each_cons(2).map(&:join), r.each_with_object([]) { |x, m| m << x }
p r.none? { |x| x == "z" }, r.min_by { |x| -x.ord }, r.group_by { |x| x < "c" }.values, r.sum("") { |x| x }
p r.reverse_each { |x| print x }, r.each_entry { |x| print x }
p (:a..:e).map { |x| x }, ("a"..."e").each { |x| print x }, ("08".."11").each { |x| print x, " " }
p ("az".."b").each { |x| print x }, ("e".."a").each { |x| p x }, ("é".."ë").map { |x| x }

# 63, 64 and 65 members, and a Range that no walk can finish
p ("a".."bk").map { 1 }.size, ("a".."bl").map { 1 }.size, ("a".."bm").map { 1 }.size, ("a"..."bm").map { 1 }.size
p ("001".."200").map { |x| x.size }.sum, ("a".."zz").map { |x| x }.last(2), ("a".."zz").each_with_index.count
p ("a".."zzzzzzzzz").each { |x| break x if x == "cc" }, ("a"..).each { |x| break x if x == "ac" }
p ("a".."zzzzzzzzz").find { |x| x.size == 3 }

# each member is a String of its own, and the ends are read when the walk starts
s = "a".dup
t = "c".dup
p (s..t).each { |x| x << "!"; print x; t << "z" if t.size == 1 }
p ("a".."c").map { |x| x.frozen? }, ("a".."c").each { |x| break x << "b" }
e = ("a".."c").each
p e.next, e.next, e.next
begin
  e.next
rescue StopIteration
  puts "the end"
end
begin
  (nil.."c").each { }
rescue TypeError => x
  puts x.message
end
def leave = ("a".."e").each { |x| return x if x == "c" }
p leave
class Range
  alias each_of_ruby each
  def each = block_given? ? each_of_ruby { |x| yield x.to_s + "?" } : super
end
("a".."c").each { |x| print x }
puts
