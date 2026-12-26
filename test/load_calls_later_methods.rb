# Methods a load statement calls that a later statement makes: which body runs at which statement
class Late
  def self.build(x) = new(x).describe
  def initialize(x)
    @x = x
  end
end

begin
  Late.build(1)
rescue NoMethodError => e
  puts "early: #{e.name}"
end

class Late
  def describe = "first #{@x}"
end
puts Late.build(2)

class Late
  def describe = "second #{@x}"
end
puts Late.build(3)

# a loop around the definition: the second round meets the first round's method
2.times do |i|
  begin
    puts Late.build(i).then { |s| Late.new(s).extra }
  rescue NoMethodError => e
    puts "no #{e.name}"
  end
  class Late
    def extra = "extra #{@x}"
  end
end

# a callback an object is given early, run late
class Bag
  include Comparable
  attr_reader :n
  def initialize(n)
    @n = n
  end
end
bags = [Bag.new(3), Bag.new(1), Bag.new(2)]
class Bag
  def <=>(other) = helper(other)
  def to_s = "bag#{n}"
end
begin
  bags.sort
rescue NoMethodError => e
  puts "sort: #{e.name}"
end
class Bag
  def helper(other) = n <=> other.n
end
puts bags.sort.join(" ")
puts "max #{bags.max}"

# a block kept and run by a later statement
KEEP = []
def keep(&b) = KEEP << b
keep { later_one }
begin
  KEEP[0].call
rescue NameError => e
  puts "kept: #{e.name}"
end
def later_one = "later one"
puts KEEP[0].call

# an eval of the program's own
module Query
  def self.eval(text) = "query #{text} #{tail}"
  def self.tail = "a"
end
puts Query.eval("x")
module Query
  def self.tail = "b"
end
puts Query.eval("y")

# literals' own methods, where the program has methods of the names
class Bytes
  def b = "Bytes#b"
  def freeze = later_freeze
  def |(o) = "or #{o}"
end
NAMES = ["a".b.freeze, "b".b.freeze].freeze
MASK = 1 | 2
p NAMES, MASK
begin
  Bytes.new.freeze
rescue NameError => e
  puts "freeze: #{e.name}"
end
class Bytes
  def later_freeze = "frozen later"
end
puts Bytes.new.freeze, Bytes.new.b, Bytes.new | 3
