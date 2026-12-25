# A call whose receiver may be any of several classes with a method_missing asks for all of them with one test.
class Echo
  def method_missing(n, *a, &b) = "Echo:#{n}:#{a.inspect}:#{b ? b.call(1) : "-"}"
  def respond_to_missing?(*) = true
end
class Count
  def initialize(x) = @x = x
  def method_missing(n, *a) = "Count#{@x}:#{n}:#{a.size}"
  def respond_to_missing?(*) = true
  def size = 42
end
class Sub < Count
  def go(x) = "Sub#go #{x}"
end
class Blank < BasicObject
  def method_missing(n, *a) = "Blank:#{n}"
end
class Fail < StandardError
  def method_missing(n, *a) = "Fail:#{n}"
  def respond_to_missing?(*) = true
end
class Items < Array
  def method_missing(n, *a) = "Items#{length}:#{n}"
  def respond_to_missing?(*) = true
end
class W1; def method_missing(n, *a) = "W1:#{n}"; def respond_to_missing?(*) = true; end
class W2; def method_missing(n, *a) = "W2:#{n}"; def respond_to_missing?(*) = true; end
class W3; def method_missing(n, *a) = "W3:#{n}"; def respond_to_missing?(*) = true; end
class W4; def method_missing(n, *a) = "W4:#{n}"; def respond_to_missing?(*) = true; end
class Plain
  def go(x) = "Plain#go #{x}"
  def size = 7
  def each_thing(a, b) = "Plain#each_thing #{yield(a + b)}"
end

def ask(o)
  puts o.go(3)
  puts o.size
  puts o.each_thing(1, 2) { |v| "blk#{v}" }
end

[Echo.new, Count.new(1), Sub.new(2), Blank.new, Fail.new, W1.new, W2.new, W3.new, W4.new, Plain.new].each { |o| ask(o) }
puts Items.new([1, 2]).go(1)

# receivers with side effects are read once
def pick(list, log)
  log << :pick
  list.shift
end
log = []
list = [Plain.new, W3.new, Echo.new, Sub.new(5), nil]
4.times { puts pick(list, log).go(9) }
p log.size
puts pick(list, log)&.go(1).inspect

# values of the builtin classes are none of them
[Count.new(3), W2.new, "abc", [1, 2], { a: 1 }].each { |o| puts o.length }
[W1.new, W4.new, 5, 2.5, :sym, nil].each { |o| puts o.to_s.class }

# an object with a singleton method of the name keeps it, another of the class does not have it
one = W1.new
def one.special = "one.special"
[one, W1.new, W2.new].each { |o| puts o.special }
