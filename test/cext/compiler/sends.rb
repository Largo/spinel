require_relative 'sends'

class Four
  def abcd = :abcd
  def axcd = :axcd
  def aycd(n) = [:aycd, n]
  def azcd(a, b = 0) = [:azcd, a, b]
  def a = :a
  def +(n) = "plus #{n}"
  def [](n) = "at #{n}"
  def total(*all) = all.sum
  def initialize(&leave) = @leave = leave
  def leave = @leave.call
  def again(n)
    CextSends.deep(self, n)
  ensure
    $ensured += 1
  end
end
class Counts
  def total(*all) = all.size
end

$ensured = 0
o = Four.new { :left }
p CextSends.four(o)
p CextSends.computed(o, :abcd, []), CextSends.computed(o, :aycd, [3]), CextSends.computed(o, :azcd, [3, 4])
p CextSends.total(o, []), CextSends.total(o, [1, 2, 3]), CextSends.total(Counts.new, [1, 2, 3, 4])
p CextSends.applied(o, [4, 5]), CextSends.applied(Counts.new, [4, 5])

3.times do |i|
  p CextSends.deep(Four.new { "left #{i}" }, 3)
  begin
    CextSends.deep(Four.new { raise ArgumentError, "raised #{i}" }, 3)
  rescue ArgumentError => e
    p e.message
  end
  p catch(:out) { CextSends.deep(Four.new { throw :out, "thrown #{i}" }, 3) }
  p [1].each { |_| CextSends.deep(Four.new { :kept }, 2); break "broken #{i}" }
  p CextSends.caught(i) { |v| CextSends.deep(Four.new { raise "deep #{v}" }, 3) }
  p CextSends.caught(i) { |v| CextSends.caught(v) { |w| raise "inner #{w}" } + ", outer" }
end
p $ensured

# as deep as CRuby goes: a call back into Ruby takes no exception frame
class Down
  def again(n) = CextSends.deep(self, n)
  def leave = :bottom
end
p CextSends.deep(Down.new, 3000)
