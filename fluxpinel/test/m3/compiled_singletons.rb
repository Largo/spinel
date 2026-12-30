# Hot methods on objects with singleton classes: the class goes with its object, and the next one can stand at its place.
module Loud
  def name = "loud #{super}"
end
module Quiet
  def name = "quiet #{super}"
end
class Thing
  attr_reader :at
  def initialize(at) = @at = at
  def name = "thing #{at}"
  def twice = "#{name}/#{name}"
end

# modules in turn: super goes on from an entry of the chain of this object
seen = Hash.new(0)
600.times do |i|
  t = Thing.new(i % 3)
  t.extend(i.even? ? Loud : Quiet)
  t.extend(Loud) if i % 5 == 0
  seen[t.twice] += 1
  GC.start if i % 150 == 149
end
p seen

# one def for many objects, each with another nest and owner
def give(o, word)
  class << o
    def tag = "#{self.class::WORD} #{word} #{super}"
    attr_accessor :word
  end
  o.word = word
  o
end
class Base
  WORD = "base"
  def tag = "end"
end
class Below < Base
  WORD = "below"
  def tag = "below #{super}"
end
seen = Hash.new(0)
600.times do |i|
  o = give((i % 3 == 0 ? Below : Base).new, i % 4)
  3.times { seen[o.tag] += 1 }
  GC.start if i % 150 == 149
end
p seen

# a constant of the singleton class
def own(o, n)
  class << o
    def read = LIMIT
  end
  o.singleton_class.const_set(:LIMIT, n) if n > 0
  o
end
LIMIT = :outer
sum = Hash.new(0)
400.times do |i|
  o = own(Object.new, i % 3)
  2.times { sum[o.read] += 1 }
  GC.start if i % 100 == 99
end
p sum

# a module in front of the singleton class
module Front
  def go(x) = super(x + 1)
end
seen = Hash.new(0)
400.times do |i|
  o = Object.new
  o.define_singleton_method(:go) { |x| x * (i % 4) }
  if i % 7 == 0
    def o.go(x) = -x
  end
  o.singleton_class.prepend(Front) if i.odd?
  2.times { |k| seen[o.go(k)] += 1 }
  GC.start if i % 100 == 99
end
p seen.sort

# classes made by the program, each with the same defs
seen = Hash.new(0)
300.times do |i|
  k = Class.new(i.even? ? Base : Below) do
    define_singleton_method(:make) { new }
    def self.build = make.tag
    def tag = "own #{super}"
  end
  2.times { seen[k.build] += 1 }
  GC.start if i % 100 == 99
end
p seen

# the first singleton class of a kind comes when the calls run already
class Late
  def a = b + 1
  def b = 1
end
l = Late.new
r = []
200.times do |i|
  if i == 150
    def l.b = 10
  end
  r << l.a
end
p r.tally, Late.new.a
