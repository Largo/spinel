# the methods of a module included into Integer, and Integer's own, on Integers
# past 64 bits: called by name, sent, asked for and taken as Method objects
module Ext
  UNIT = 3
  module Core
    def twice(k = 0) = self * 2 + k
    def show = "<#{helper(1)}>"
    def unit = self * Ext::UNIT
    def bit_length = "not this one"
  end
end
class Integer
  include Ext::Core
  def own = self + 5
  private
  def helper(n) = self + n
end
class String
  def own = "own #{self}"
end

BIG = 2**70

# known to be a Bignum
p 5.twice, (2**64).twice(1), (2**64).show, (2**65).unit, (2**65).own
p (2**64).bit_length
# known at run time
[5, BIG, -BIG, "x"].each do |x|
  next p(x.own) unless x.is_a?(Integer)
  p x.twice, x.twice(3), x.show, x.unit, x.own, x.bit_length
end
p [1, BIG].map(&:twice), [1, BIG].map(&:own)

# arguments only the run counts, a safe navigation
def spread(x, *a) = x.twice(*a)
def lead(x, *a) = x.twice(3, *a)
def every(x, *a, **k) = x.twice(*a, **k)
def safe(x) = x&.twice(4)
p [1, BIG].map { |x| spread(x) }, [1, BIG].map { |x| spread(x, 2) }, [1, BIG].map { |x| lead(x) }
p [1, BIG].map { |x| every(x) }, [1, BIG].map { |x| every(x, 2) }, [1, nil, BIG].map { |x| safe(x) }
[1, BIG].each do |x|
  spread(x, 1, 2)
rescue ArgumentError => e
  puts e.message
end

# send
p BIG.send(:twice, 1), BIG.send(:own), BIG.send(:helper, 2), BIG.public_send(:twice)
p [BIG, 4].map { |x| x.public_send(:own) }
p [BIG, 4].map { |x| x.__send__(:twice, 1) }
n = [:own, :twice].last
p [BIG, 3].map { |x| x.send(n) }, BIG.send(n)

# Method objects
p BIG.method(:own).call, BIG.method(:twice).call(5), 3.method(:twice).owner
p [1, BIG].map { |x| x.method(:twice).call(2) }
p [1, BIG].map { |x| x.method(:own).to_proc.call }

# respond_to?
def ask(x) = [x.respond_to?(:twice), x.respond_to?(:own), x.respond_to?(:helper), x.respond_to?(:helper, true),
              x.respond_to?(:zork), x.respond_to?(:pow)]
def ask_big(x) = [x.respond_to?(:twice), x.respond_to?(:own), x.respond_to?(:helper), x.respond_to?(:zork)]
[3, BIG, "a", nil, 2.5].each { |x| p ask(x) }
p ask_big(2**64)
p BIG.is_a?(Ext::Core), [BIG, 3, "a", nil].map { |x| Ext::Core === x }
