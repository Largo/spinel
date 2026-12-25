require_relative 'stub_roots'

# each method has a second owner, so the call is a dispatch, which holds no argument for the stub
class Symbol
  def pair(a) = [self, a, yield(a)]
end
class OtherRoots
  def same(a) = [a]
  def both(a, b) = [a, b, yield(a, b)]
end
def range(i) = i < 0 ? :none : (1..i)
def owner(i) = i < 0 ? OtherRoots.new : StubRoots.new
def both(o, i, &block) = o.both("text #{i}", 2**70 * i, &block)

wrong = []
60.times do |i|
  junk = "x" * (i % 7)
  got = range(i).pair(5..7) { |r| junk = [i..i + 9]; r.sum }
  wrong << got unless got == [1..i, 5..7, 18]
  got = both(owner(i), i) { |a, b| "#{a}, #{b}" }
  wrong << got unless got == ["text #{i}", 2**70 * i, "text #{i}, #{2**70 * i}"]
end
p wrong.size, wrong.first
