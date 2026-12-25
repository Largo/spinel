# A send of a computed name with a literal block, on a receiver whose class may miss the name: every arm, and the
# method_missing of each, runs the one block.
class Miss
  def method_missing(n, *a)
    return "none:#{n}" unless block_given?
    r = [yield(:mm, 1), yield(n, a.size)]
    "Miss:#{n}:#{r.inspect}"
  end
  def respond_to_missing?(*) = true
  def own = "own:#{yield(:own, 0)}"
end
class Other
  def initialize(k) = @k = k
  def method_missing(n, *a) = "Other#{@k}:#{n}:#{yield(n, @k)}"
  def respond_to_missing?(*) = true
  def tokens
    yield :a, 1
    yield :b, 2
    yield nil, 3
  end
end
class Lexer
  def tokens
    yield :x, 10
    yield :y, 20
    yield nil, 30
  end
  def pairs = yield(:p, 5)
end

class Parser
  attr_reader :seen
  def initialize = @seen = []
  def parse(recv, mid)
    count = 0
    r = recv.__send__(mid) do |tok, val|
      count += 1
      unless tok
        @seen << [:end, val]
        next -1
      end
      i = val + 1
      i += 1 while i % 3 != 0
      @seen << [tok, i, count]
      i
    end
    [r, count]
  end
  def first(recv, mid)
    recv.__send__(mid) { |tok, val| return [tok, val] }
    :none
  end
  def stop(recv, mid) = recv.__send__(mid) { |tok, val| break val if val != 1 }
end

[[Lexer.new, :tokens], [Lexer.new, :pairs], [Other.new(4), :tokens], [Other.new(5), :pairs], [Miss.new, :tokens],
 [Miss.new, "own"], [Miss.new, :zork]].each do |recv, mid|
  pr = Parser.new
  p pr.parse(recv, mid)
  p pr.seen
  p pr.first(recv, mid)
  p pr.stop(recv, mid)
end
