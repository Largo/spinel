# Methods the program gives Integer, on values only the run knows, where a line of a method has no form for an Integer
# past 64 bits (a Range that ends at self): the program builds, every other Integer is answered as in CRuby, and a
# big one that reaches the line raises NotImplementedError there.
module Primes
  def prime?
    return false if self < 2
    (2..Integer.sqrt(self)).none? { |d| (self % d).zero? }
  end
end
# constants a method finds by its place
module Plural
  LIMIT = 10
  STEP, SHOWN = 2, "n"
  Pair = Struct.new(:n, :half)
  class TooBig < StandardError; end
  module Words
    LIMIT = 100
    def many? = self > LIMIT
    def mark = "#{Pair.new(self, self / STEP).half}#{SHOWN}"
  end
  def big? = self > LIMIT
  def describe = "#{self} is #{big? ? "big" : "small"}"
  def fit = big? ? raise(TooBig, "#{self} > #{LIMIT}") : Pair.new(self, self / 2)
end
class Integer
  include Primes
  include Plural
  include Plural::Words
  def rng = (0...self)
  def slices(&blk) = rng.each_slice(2, &blk)
  def pad(n) = (0...self).map { |i| i + n }
  def below
    return "none" if self < 1
    (0...self).each { |i| yield i }
    "done"
  end
end
[3, 9, "z"].each { |v| p v.prime? if v.is_a?(Integer) }
[1, 12, "x"].each { |e| puts e.describe if e.is_a?(Integer) }
[2, nil].each { |v| p v&.rng, v&.pad(3) }
[2, "a"].each { |v| v.slices { |x| p x } if v.is_a?(Integer) }
[-1, 2, "a"].each { |v| p v.below { |x| p x } if v.is_a?(Integer) }

big = [2**70, "a"].first
p big.describe, big.many?, big.mark, big.big?
[big, 4].each do |v|
  p v.fit.half
rescue Plural::TooBig => e
  puts e.message
end
p (-big).prime?, (-big).below { |x| p x }

# what a big Integer has no form for raises where it stands: never another answer
def tried(what)
  yield
  "#{what} answered or refused"
rescue NotImplementedError => e
  e.message.include?("Bignum") ? "#{what} answered or refused" : e.message
end
puts tried("rng") { big&.rng }
puts tried("slices") { big.slices { |x| break x } }, tried("below") { big.below { |x| break x } }
